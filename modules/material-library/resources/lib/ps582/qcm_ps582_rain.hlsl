// Registered private own PS582 finite rain source-order leaves; native execution remains unverified.
// requires: qcm_ps582_own_emission
// Original DXBC 58220f56cb986849d7ffba03e345a5db5648056ca2cc01b269e54f20568b0f1e.
// F-lines: own text SHA38a1e21abfc6c2cc1438df9324ec0a917071f5e350badda67512423a143c807a.
// Compose unchanged177 qcm_ps582_e_* types/gates; no entries/resources/derivatives/registration.
// Bit2 includes mandatory source5010 Log(0). It is NOT evaluated as WGSL log2(0).
// The boundary function refuses that path; separate qualified continuation is explicitly a cut.

struct qcm_ps582_rain_PreludeInput {
    qcm_ps582_e_Scalar reach4861;
    qcm_ps582_e_Vec3 negative_view667;
    qcm_ps582_e_Vec3 preglobal_normal3531;
    qcm_ps582_e_Scalar original_mask3729;
    qcm_ps582_e_Vec3 global_normal4854;
    qcm_ps582_e_Word reload40_w4869;
    qcm_ps582_e_Scalar s_minus_tenth3554;
    qcm_ps582_e_Vec2 reload88_xy;
    qcm_ps582_e_Scalar global_g4845;
    qcm_ps582_e_Scalar scalar3547;
    qcm_ps582_e_Vec3 position3736;
    qcm_ps582_e_Vec3 camera6_xyz;
    qcm_ps582_e_Vec3 scene624_xyz;
    qcm_ps582_e_Scalar scene649_x;
    qcm_ps582_e_Gate same_source_scope;
};
qcm_ps582_rain_PreludeInput qcm_ps582_rain_PreludeInput_make(qcm_ps582_e_Scalar reach4861, qcm_ps582_e_Vec3 negative_view667, qcm_ps582_e_Vec3 preglobal_normal3531, qcm_ps582_e_Scalar original_mask3729, qcm_ps582_e_Vec3 global_normal4854, qcm_ps582_e_Word reload40_w4869, qcm_ps582_e_Scalar s_minus_tenth3554, qcm_ps582_e_Vec2 reload88_xy, qcm_ps582_e_Scalar global_g4845, qcm_ps582_e_Scalar scalar3547, qcm_ps582_e_Vec3 position3736, qcm_ps582_e_Vec3 camera6_xyz, qcm_ps582_e_Vec3 scene624_xyz, qcm_ps582_e_Scalar scene649_x, qcm_ps582_e_Gate same_source_scope) { qcm_ps582_rain_PreludeInput result_struct = {reach4861, negative_view667, preglobal_normal3531, original_mask3729, global_normal4854, reload40_w4869, s_minus_tenth3554, reload88_xy, global_g4845, scalar3547, position3736, camera6_xyz, scene624_xyz, scene649_x, same_source_scope}; return result_struct; }
struct qcm_ps582_rain_Prelude {
    uint issues; uint computed; uint rain_executed;
    float view_dot4864; float inverse_mask4865; float up4867;
    uint class4871; float micro_complement4878; float amount4907;
    float distance4920; float fade4931; float mask4933; uint near4936;
    float3 normal4854;
};
struct qcm_ps582_rain_Effects {
    uint issues; uint computed; uint flags4939; float strength4952;
    uint enabled4953;
};
struct qcm_ps582_rain_Plane {
    uint issues; uint computed; uint enabled; uint flags4939;
    float2 uv4981; float gradient4985; uint x_axis4973; uint y_axis4975;
    float3 normal4854; float position4853;
};
struct qcm_ps582_rain_DropPrelude {
    uint issues; uint computed; uint bit2_active; uint log_pending;
    float phase4994; float2 direction5003; float negative5005;
    float gradient5007; float log_argument5009;
};
struct qcm_ps582_rain_Request {
    uint issues; uint computed; uint required; uint qualified_cut;
    float2 uv; float2 ddx; float2 ddy;
};
struct qcm_ps582_rain_Procedural {
    uint issues; uint computed; uint qualified_cut;
    float intensity; float3 normal;
};
struct qcm_ps582_rain_RivuletRequest {
    uint issues; uint computed; uint required;
    float tilt5089; float2 uv; float2 ddx; float2 ddy;
};
struct qcm_ps582_rain_Basis {
    qcm_ps582_e_Vec4 quaternion4857;
    qcm_ps582_e_Vec3 object_tangent60;
    qcm_ps582_e_Vec3 object_bitangent291;
    qcm_ps582_e_Vec3 object_normal279;
    qcm_ps582_e_Vec3 world_normal204;
    qcm_ps582_e_Vec3 world_tangent2676;
    qcm_ps582_e_Vec3 world_bitangent2679;
    qcm_ps582_e_Gate same_source_scope;
};
qcm_ps582_rain_Basis qcm_ps582_rain_Basis_make(qcm_ps582_e_Vec4 quaternion4857, qcm_ps582_e_Vec3 object_tangent60, qcm_ps582_e_Vec3 object_bitangent291, qcm_ps582_e_Vec3 object_normal279, qcm_ps582_e_Vec3 world_normal204, qcm_ps582_e_Vec3 world_tangent2676, qcm_ps582_e_Vec3 world_bitangent2679, qcm_ps582_e_Gate same_source_scope) { qcm_ps582_rain_Basis result_struct = {quaternion4857, object_tangent60, object_bitangent291, object_normal279, world_normal204, world_tangent2676, world_bitangent2679, same_source_scope}; return result_struct; }
struct qcm_ps582_rain_Result {
    uint issues; uint computed; uint rain_active; uint qualified_cut;
    float original_view_dot4864; float one_minus_mask4865;
    float s_cubic_complement4878; float amount4907; float distance_fade4931;
    float mask_max4933; float3 normal5272; float weight5275;
};
uint qcm_ps582_rain_scalar(qcm_ps582_e_Scalar x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_rain_vec2(qcm_ps582_e_Vec2 x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite2(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_rain_vec3(qcm_ps582_e_Vec3 x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite3(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_rain_vec4(qcm_ps582_e_Vec4 x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite4(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_rain_boolean(qcm_ps582_e_Word x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((x.value > 1u)) { return i | qcm_ps582_e_DOMAIN; }
    return i;
}
// Exact half-way word recognition only; not a replacement rounding kernel.
// WGSL round's unspecified tie direction cannot silently stand for original Round_ne5108.
bool qcm_ps582_rain_round_tie(float v) {
    uint magnitude = asuint(v) & 0x7fffffffu;
    uint exponent = magnitude >> 23u;
    if ((exponent < 126u || exponent >= 150u)) { return false; }
    if ((exponent == 126u)) { return magnitude == 0x3f000000u; }
    uint shift = 150u - exponent; // exponent127..149 -> shift23..1, both shifts defined.
    uint fractional_mask = (1u << shift) - 1u;
    uint halfway = 1u << (shift - 1u);
    return (magnitude & fractional_mask) == halfway;
}

// Only active4861 inputs are consumed; actual inactive predecessor is not a fake rain result.
qcm_ps582_rain_Prelude qcm_ps582_rain_prelude(qcm_ps582_e_Profile profile,
    qcm_ps582_rain_PreludeInput x) {
    qcm_ps582_rain_Prelude r = (qcm_ps582_rain_Prelude)0;
    r.issues = profile.issues | qcm_ps582_e_gate(x.same_source_scope)
        | qcm_ps582_rain_scalar(x.reach4861);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((x.reach4861.value == 0.0)) { r.computed = 1u; return r; }
    r.rain_executed = 1u;
    r.issues = qcm_ps582_rain_vec3(x.negative_view667)
        | qcm_ps582_rain_vec3(x.preglobal_normal3531)
        | qcm_ps582_rain_scalar(x.original_mask3729)
        | qcm_ps582_rain_vec3(x.global_normal4854)
        | qcm_ps582_e_gate(x.reload40_w4869.gate)
        | qcm_ps582_rain_scalar(x.s_minus_tenth3554);
    if ((r.issues != 0u)) { return r; }
    precise float v4864 = dot(x.negative_view667.value, x.preglobal_normal3531.value); // %4864, F5907
    if ((!qcm_ps582_e_finite(v4864))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4865 = 1.0 - x.original_mask3729.value; // %4865, F5908
    if ((!qcm_ps582_e_finite(v4865))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4866 = dot(x.global_normal4854.value, float3(0.0, 0.0, 1.0)); // %4866, F5909
    if ((!qcm_ps582_e_finite(v4866))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4867 = clamp(v4866, 0.0, 1.0); // %4867, F5910
    if ((!qcm_ps582_e_finite(v4867))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    uint v4870 = x.reload40_w4869.value >> 3u;
    uint v4871 = v4870 & 15u; // F5913..14 actual reload, not earlier class3648.
    precise float v4872 = x.s_minus_tenth3554.value * 10.0; // %4872, F5915
    if ((!qcm_ps582_e_finite(v4872))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4873 = clamp(v4872, 0.0, 1.0); // %4873, F5916
    if ((!qcm_ps582_e_finite(v4873))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4874 = v4873 * 2.0; // %4874, F5917
    if ((!qcm_ps582_e_finite(v4874))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4875 = 3.0 - v4874; // %4875, F5918
    if ((!qcm_ps582_e_finite(v4875))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4876 = v4873 * v4873; // %4876, F5919
    if ((!qcm_ps582_e_finite(v4876))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4877 = v4876 * v4875; // %4877, F5920
    if ((!qcm_ps582_e_finite(v4877))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4878 = 1.0 - v4877; // %4878, F5921
    if ((!qcm_ps582_e_finite(v4878))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.issues = qcm_ps582_e_gate(x.reload88_xy.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(x.reload88_xy.value.y))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4907 = x.reload88_xy.value.y; // %4882 >=0 genuine direct predecessor.
    if ((v4907 < 0.0)) {
        if ((!qcm_ps582_e_finite(x.reload88_xy.value.x))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v4895 = x.reload88_xy.value.x;
        if ((v4895 < 0.0)) {
            int v4889 = asint(v4871) - 1; // nsw, bounded class0..15 -> -1..14.
            bool v4890 = asuint(v4889) > 9u;
            bool v4891 = v4871 == 11u;
            bool v4892 = v4891 || v4890;
            v4895 = select(v4892, 0.0, 1.0);
        }
        r.issues = qcm_ps582_rain_scalar(x.global_g4845) | qcm_ps582_rain_scalar(x.scalar3547);
        if ((r.issues != 0u)) { return r; }
    precise float v4896 = 1.0 - x.global_g4845.value; // %4896, F5945
    if ((!qcm_ps582_e_finite(v4896))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4897 = v4895 * v4896; // %4897, F5946
    if ((!qcm_ps582_e_finite(v4897))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4898 = v4897 + x.global_g4845.value; // %4898, F5947
    if ((!qcm_ps582_e_finite(v4898))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4899 = 1.0 - v4898; // %4899, F5948
    if ((!qcm_ps582_e_finite(v4899))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4900 = v4899 * x.scalar3547.value; // %4900, F5949
    if ((!qcm_ps582_e_finite(v4900))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4901 = asfloat(0x3f19999au) - v4898; // %4901, F5950
    if ((!qcm_ps582_e_finite(v4901))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4902 = v4901 - v4900; // %4902, F5951
    if ((!qcm_ps582_e_finite(v4902))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4903 = v4902 * asfloat(0x40555555u); // %4903, F5952
    if ((!qcm_ps582_e_finite(v4903))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4904 = clamp(v4903, 0.0, 1.0); // %4904, F5953
    if ((!qcm_ps582_e_finite(v4904))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4905 = v4904 * v4878; // %4905, F5954
    if ((!qcm_ps582_e_finite(v4905))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v4907 = v4905;
    }
    r.issues = qcm_ps582_rain_vec3(x.position3736) | qcm_ps582_rain_vec3(x.camera6_xyz)
        | qcm_ps582_e_gate(x.scene624_xyz.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(x.scene624_xyz.value.x))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4912 = x.position3736.value.x - x.camera6_xyz.value.x; // %4912, F5963
    if ((!qcm_ps582_e_finite(v4912))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4913 = x.position3736.value.y - x.camera6_xyz.value.y; // %4913, F5964
    if ((!qcm_ps582_e_finite(v4913))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4914 = x.position3736.value.z - x.camera6_xyz.value.z; // %4914, F5965
    if ((!qcm_ps582_e_finite(v4914))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4915 = v4912 * v4912; // %4915, F5966
    if ((!qcm_ps582_e_finite(v4915))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4916 = v4913 * v4913; // %4916, F5967
    if ((!qcm_ps582_e_finite(v4916))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4917 = v4915 + v4916; // %4917, F5968
    if ((!qcm_ps582_e_finite(v4917))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4918 = v4914 * v4914; // %4918, F5969
    if ((!qcm_ps582_e_finite(v4918))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4919 = v4917 + v4918; // %4919, F5970
    if ((!qcm_ps582_e_finite(v4919))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v4919 < 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v4920 = sqrt(v4919); // %4920, F5971
    if ((!qcm_ps582_e_finite(v4920))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4931 = 0.0; // actual distance > scene624.x predecessor.
    if ((!(v4920 > x.scene624_xyz.value.x))) {
        if ((!qcm_ps582_e_finite2(x.scene624_xyz.value.yz))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4927 = mad(v4920, x.scene624_xyz.value.y, x.scene624_xyz.value.z); // %4927, F5980
    if ((!qcm_ps582_e_finite(v4927))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4928 = clamp(v4927, 0.0, 1.0); // %4928, F5981
    if ((!qcm_ps582_e_finite(v4928))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4929 = 1.0 - v4928; // %4929, F5982
    if ((!qcm_ps582_e_finite(v4929))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v4931 = v4929;
    }
    precise float v4932 = max(x.original_mask3729.value, x.reach4861.value); // %4932, F5987
    if ((!qcm_ps582_e_finite(v4932))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4933 = max(v4932, 0.0); // %4933, F5988
    if ((!qcm_ps582_e_finite(v4933))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.issues = qcm_ps582_rain_scalar(x.scene649_x);
    if ((r.issues != 0u)) { return r; }
    r.view_dot4864 = v4864; r.inverse_mask4865 = v4865; r.up4867 = v4867;
    r.class4871 = v4871; r.micro_complement4878 = v4878; r.amount4907 = v4907;
    r.distance4920 = v4920; r.fade4931 = v4931; r.mask4933 = v4933;
    r.near4936 = select(v4920 < x.scene649_x.value, 1u, 0u);
    r.normal4854 = x.global_normal4854.value; r.computed = 1u; return r;
}

qcm_ps582_rain_Effects qcm_ps582_rain_effects(qcm_ps582_rain_Prelude p, qcm_ps582_e_Word scene619_x,
    qcm_ps582_e_Scalar source_s3543) {
    qcm_ps582_rain_Effects r = (qcm_ps582_rain_Effects)0;
    r.issues = p.issues;
    if ((p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((p.rain_executed != 1u || p.near4936 != 1u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_e_gate(scene619_x.gate) | qcm_ps582_rain_scalar(source_s3543);
    if ((r.issues != 0u)) { return r; }
    uint v4940 = scene619_x.value & 6u;
    precise float v4942 = select(v4940 != 0u, 1.0, 0.0);
    bool v4943 = source_s3543.value > asfloat(0x3dcccccdu);
    bool v4944 = p.amount4907 < 0.75;
    precise float v4946 = select(v4943 || v4944, 1.0, 0.0);
    precise float v4947 = v4946 * p.inverse_mask4865; // %4947, F6004
    if ((!qcm_ps582_e_finite(v4947))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4948 = v4947 * v4942; // %4948, F6005
    if ((!qcm_ps582_e_finite(v4948))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4949 = p.mask4933 * asfloat(0x409fffffu); // %4949, F6006
    if ((!qcm_ps582_e_finite(v4949))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4950 = v4949 + asfloat(0xbfffffffu); // %4950, F6007
    if ((!qcm_ps582_e_finite(v4950))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4951 = clamp(v4950, 0.0, 1.0); // %4951, F6008
    if ((!qcm_ps582_e_finite(v4951))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4952 = min(v4948, v4951); // %4952, F6009
    if ((!qcm_ps582_e_finite(v4952))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.flags4939 = scene619_x.value; r.strength4952 = v4952;
    r.enabled4953 = select(v4952 > 0.0, 1u, 0u); r.computed = 1u; return r;
}

qcm_ps582_rain_Plane qcm_ps582_rain_plane(qcm_ps582_rain_Prelude p, qcm_ps582_rain_Effects e,
    qcm_ps582_e_Vec3 position4851, qcm_ps582_e_Vec2 scene621_xy,
    qcm_ps582_e_Scalar source629) {
    qcm_ps582_rain_Plane r = (qcm_ps582_rain_Plane)0;
    r.issues = p.issues | e.issues;
    if ((p.computed != 1u || e.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.normal4854 = p.normal4854;
    if ((e.enabled4953 != 1u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_rain_vec3(position4851) | qcm_ps582_rain_vec2(scene621_xy)
        | qcm_ps582_rain_scalar(source629);
    if ((r.issues != 0u)) { return r; }
    precise float v4955 = position4851.value.x * asfloat(0x3e19999au); // %4955, F6014
    if ((!qcm_ps582_e_finite(v4955))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4956 = position4851.value.y * asfloat(0x3e19999au); // %4956, F6015
    if ((!qcm_ps582_e_finite(v4956))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4957 = position4851.value.z * asfloat(0x3e19999au); // %4957, F6016
    if ((!qcm_ps582_e_finite(v4957))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4958 = p.normal4854.x * p.normal4854.x; // %4958, F6017
    if ((!qcm_ps582_e_finite(v4958))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4959 = p.normal4854.y * p.normal4854.y; // %4959, F6018
    if ((!qcm_ps582_e_finite(v4959))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4960 = p.normal4854.z * p.normal4854.z; // %4960, F6019
    if ((!qcm_ps582_e_finite(v4960))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4961 = v4958 * v4958; // %4961, F6020
    if ((!qcm_ps582_e_finite(v4961))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4962 = v4959 * v4959; // %4962, F6021
    if ((!qcm_ps582_e_finite(v4962))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4963 = v4960 * v4960; // %4963, F6022
    if ((!qcm_ps582_e_finite(v4963))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4964 = v4962 + v4961; // %4964, F6023
    if ((!qcm_ps582_e_finite(v4964))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4965 = v4964 + v4963; // %4965, F6024
    if ((!qcm_ps582_e_finite(v4965))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v4965 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v4966 = 1.0 / v4965; // %4966, F6025
    if ((!qcm_ps582_e_finite(v4966))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4967 = v4966 * v4961; // %4967, F6026
    if ((!qcm_ps582_e_finite(v4967))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4970 = scene621_xy.value.x * source629.value; // %4970, F6029
    if ((!qcm_ps582_e_finite(v4970))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4972 = v4970 + scene621_xy.value.y; // %4972, F6031
    if ((!qcm_ps582_e_finite(v4972))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    bool b4973 = v4972 <= v4967;
    precise float v4974 = v4966 * v4964; // %4974, F6033
    if ((!qcm_ps582_e_finite(v4974))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    bool b4975 = v4972 <= v4974;
    bool b4977 = b4973 || !b4975;
    precise float a4978 = select(b4973, v4956, v4955);
    precise float a4979 = select(b4973, v4957, v4956);
    precise float v4980 = position4851.value.x * asfloat(0xbe19999au); // %4980, F6039
    if ((!qcm_ps582_e_finite(v4980))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float a4981 = select(b4977, a4978, v4980);
    precise float a4982 = select(b4977, a4979, v4957);
    bool b4983 = b4973 || b4975;
    // Preserve exact source literal signed zeros; never replace this with an inferred derivative.
    precise float a4984 = select(b4973, 0.0, asfloat(0x80000000u));
    precise float a4985 = select(b4983, a4984, 0.0);
    r.uv4981 = float2(a4981, a4982); r.gradient4985 = a4985;
    r.x_axis4973 = select(b4973, 1u, 0u); r.y_axis4975 = select(b4975, 1u, 0u);
    r.flags4939 = e.flags4939; r.position4853 = position4851.value.z;
    r.enabled = 1u; r.computed = 1u; return r;
}

// Stops immediately BEFORE Log5010. computed certifies only4988..5009, never the Log or its branch.
qcm_ps582_rain_DropPrelude qcm_ps582_rain_drop_prelude(qcm_ps582_rain_Plane p,
    qcm_ps582_e_Scalar scene649_y) {
    qcm_ps582_rain_DropPrelude r = (qcm_ps582_rain_DropPrelude)0;
    r.issues = p.issues;
    if ((p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((p.enabled != 1u || (p.flags4939 & 2u) == 0u)) { r.computed = 1u; return r; }
    r.bit2_active = 1u;
    precise float v4989 = floor(p.uv4981.x); // %4989, F6050
    if ((!qcm_ps582_e_finite(v4989))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4990 = floor(p.uv4981.y); // %4990, F6051
    if ((!qcm_ps582_e_finite(v4990))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4991 = dot(float2(v4989, v4990), float2(asfloat(0x3d897143u), asfloat(0x3bbf4590u))); // %4991, F6052
    if ((!qcm_ps582_e_finite(v4991))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4992 = frac(v4991); // %4992, F6053
    if ((!qcm_ps582_e_finite(v4992))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4993 = v4992 * asfloat(0x4253ee82u); // %4993, F6054
    if ((!qcm_ps582_e_finite(v4993))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4994 = frac(v4993); // %4994, F6055
    if ((!qcm_ps582_e_finite(v4994))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4995 = v4994 * 4.0; // %4995, F6056
    if ((!qcm_ps582_e_finite(v4995))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4996 = v4995 % 4.0; // %4996, F6057
    if ((!qcm_ps582_e_finite(v4996))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v4996 < -2147483648.0 || v4996 >= 2147483648.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    int v4997 = int(v4996);
    precise float2 d5003 = ((float2)(0.0));
    switch (v4997) {
        case 0: { d5003 = float2(0.0, 1.0);  break; }
        case 1: { d5003 = float2(1.0, 0.0);  break; }
        case 2: { d5003 = float2(0.0, -1.0);  break; }
        case 3: { d5003 = float2(-1.0, 0.0);  break; }
        default: { break; }
    }
    precise float v5005 = asfloat(0x80000000u) - d5003.x; // %5005, F6081
    if ((!qcm_ps582_e_finite(v5005))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.issues = qcm_ps582_rain_scalar(scene649_y);
    if ((r.issues != 0u)) { return r; }
    precise float v5007 = p.gradient4985 * scene649_y.value; // %5007, F6083
    if ((!qcm_ps582_e_finite(v5007))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5008 = dot(float2(v5007, 0.0), float2(v5007, 0.0)); // %5008, F6084
    if ((!qcm_ps582_e_finite(v5008))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5009 = max(v5008, v5008); // %5009, F6085
    if ((!qcm_ps582_e_finite(v5009))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.phase4994 = v4994; r.direction5003 = d5003; r.negative5005 = v5005;
    r.gradient5007 = v5007; r.log_argument5009 = v5009;
    r.log_pending = 1u; r.computed = 1u; return r;
}
qcm_ps582_rain_Procedural qcm_ps582_rain_drop_native_boundary(qcm_ps582_rain_DropPrelude d) {
    qcm_ps582_rain_Procedural r = (qcm_ps582_rain_Procedural)0;
    r.issues = d.issues;
    if ((d.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((d.bit2_active != 1u)) { r.computed = 1u; return r; }
    // There is no finite Log5010 result for the source +/-zero gradient. No WGSL Inf assumption.
    r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED;
    return r;
}

// Qualified source5013 continuation CUT, not a computation of the missing Log or a normal LOD.
qcm_ps582_rain_Request qcm_ps582_rain_drop_request(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_DropPrelude d, qcm_ps582_e_Word source_branch5013,
    qcm_ps582_e_Gate same_log_scope) {
    qcm_ps582_rain_Request r = (qcm_ps582_rain_Request)0;
    r.issues = p.issues | d.issues;
    if ((p.computed != 1u || d.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((d.bit2_active != 1u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_rain_boolean(source_branch5013) | qcm_ps582_e_gate(same_log_scope);
    if ((r.issues != 0u)) { return r; }
    r.qualified_cut = 1u;
    if ((source_branch5013.value == 0u)) { r.computed = 1u; return r; }
    precise float v5015 = p.uv4981.x * d.negative5005; // %5015, F6093
    if ((!qcm_ps582_e_finite(v5015))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5016 = mad(p.uv4981.y, d.direction5003.y, v5015); // %5016, F6094
    if ((!qcm_ps582_e_finite(v5016))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5017 = d.direction5003.y * p.uv4981.x; // %5017, F6095
    if ((!qcm_ps582_e_finite(v5017))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5018 = mad(p.uv4981.y, d.direction5003.x, v5017); // %5018, F6096
    if ((!qcm_ps582_e_finite(v5018))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5019 = frac(v5018); // %5019, F6097
    if ((!qcm_ps582_e_finite(v5019))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5020 = frac(v5016); // %5020, F6098
    if ((!qcm_ps582_e_finite(v5020))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.uv = float2(v5019, v5020);
    r.ddx = float2(d.gradient5007, 0.0); r.ddy = r.ddx;
    r.required = 1u; r.computed = 1u; return r;
}
qcm_ps582_rain_Procedural qcm_ps582_rain_drop_consume(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_DropPrelude d, qcm_ps582_rain_Request q,
    qcm_ps582_e_Scalar mask4933, qcm_ps582_e_Vec4 sample5022,
    qcm_ps582_e_Vec2 scene646_zw, qcm_ps582_e_Word source_branch5054,
    qcm_ps582_e_Scalar source_lod_minus_one5056, qcm_ps582_e_Gate same_sample_log_scope) {
    qcm_ps582_rain_Procedural r = (qcm_ps582_rain_Procedural)0;
    r.issues = p.issues | d.issues | q.issues;
    if ((p.computed != 1u || d.computed != 1u || q.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.qualified_cut = q.qualified_cut;
    if ((q.required != 1u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_rain_scalar(mask4933) | qcm_ps582_rain_vec4(sample5022)
        | qcm_ps582_rain_vec2(scene646_zw) | qcm_ps582_e_gate(same_sample_log_scope);
    if ((r.issues != 0u)) { return r; }
    if ((mask4933.value <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5028 = scene646_zw.value.y + sample5022.value.w; // %5028, F6106
    if ((!qcm_ps582_e_finite(v5028))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5029 = frac(v5028); // %5029, F6107
    if ((!qcm_ps582_e_finite(v5029))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5031 = v5029 + 1.0; // %5031, F6109
    if ((!qcm_ps582_e_finite(v5031))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5032 = select(v5029 < d.phase4994, v5031, v5029); // %5032, F6110
    if ((!qcm_ps582_e_finite(v5032))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5033 = v5032 - d.phase4994; // %5033, F6111
    if ((!qcm_ps582_e_finite(v5033))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5034 = v5033 / mask4933.value; // %5034, F6112
    if ((!qcm_ps582_e_finite(v5034))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5035 = clamp(v5034, 0.0, 1.0); // %5035, F6113
    if ((!qcm_ps582_e_finite(v5035))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5036 = v5035 * 2.0; // %5036, F6114
    if ((!qcm_ps582_e_finite(v5036))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5037 = 3.0 - v5036; // %5037, F6115
    if ((!qcm_ps582_e_finite(v5037))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5038 = v5035 * v5035; // %5038, F6116
    if ((!qcm_ps582_e_finite(v5038))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5039 = v5038 * v5037; // %5039, F6117
    if ((!qcm_ps582_e_finite(v5039))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Independent second Log domain, even if scene646.z or the output amount is zero.
    if ((v5039 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5041 = log2(v5039); // %5041, F6119
    if ((!qcm_ps582_e_finite(v5041))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5042 = v5041 * scene646_zw.value.x; // %5042, F6120
    if ((!qcm_ps582_e_finite(v5042))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5043 = exp2(v5042); // %5043, F6121
    if ((!qcm_ps582_e_finite(v5043))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5044 = 1.0 - v5043; // %5044, F6122
    if ((!qcm_ps582_e_finite(v5044))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5045 = v5044 * sample5022.value.z; // %5045, F6123
    if ((!qcm_ps582_e_finite(v5045))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5046 = sample5022.value.x * 2.0; // %5046, F6124
    if ((!qcm_ps582_e_finite(v5046))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5047 = sample5022.value.y * 2.0; // %5047, F6125
    if ((!qcm_ps582_e_finite(v5047))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5048 = v5046 + -1.0; // %5048, F6126
    if ((!qcm_ps582_e_finite(v5048))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5049 = v5047 + -1.0; // %5049, F6127
    if ((!qcm_ps582_e_finite(v5049))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5050 = dot(float2(v5048, v5049), float2(v5048, v5049)); // %5050, F6128
    if ((!qcm_ps582_e_finite(v5050))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5051 = 1.0 - v5050; // %5051, F6129
    if ((!qcm_ps582_e_finite(v5051))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5052 = clamp(v5051, 0.0, 1.0); // %5052, F6130
    if ((!qcm_ps582_e_finite(v5052))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5053 = sqrt(v5052); // %5053, F6131
    if ((!qcm_ps582_e_finite(v5053))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.issues = qcm_ps582_rain_boolean(source_branch5054);
    if ((r.issues != 0u)) { return r; }
    precise float a5060 = v5045;
    if ((source_branch5054.value == 1u)) {
        r.issues = qcm_ps582_rain_scalar(source_lod_minus_one5056);
        if ((r.issues != 0u)) { return r; }
    precise float v5057 = v5045 * source_lod_minus_one5056.value; // %5057, F6137
    if ((!qcm_ps582_e_finite(v5057))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5058 = v5045 - v5057; // %5058, F6138
    if ((!qcm_ps582_e_finite(v5058))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        a5060 = v5058;
    }
    precise float v5061 = v5048 * d.direction5003.y; // %5061, F6143
    if ((!qcm_ps582_e_finite(v5061))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5062 = mad(d.negative5005, v5049, v5061); // %5062, F6144
    if ((!qcm_ps582_e_finite(v5062))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5063 = v5048 * d.direction5003.x; // %5063, F6145
    if ((!qcm_ps582_e_finite(v5063))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5064 = mad(d.direction5003.y, v5049, v5063); // %5064, F6146
    if ((!qcm_ps582_e_finite(v5064))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5065 = abs(v5053); // %5065, F6147
    if ((!qcm_ps582_e_finite(v5065))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    float3 n5081 = (float3)0;
    if ((p.x_axis4973 == 1u)) {
    precise float v5067 = v5065 * p.normal4854.x; // %5067, F6151
    if ((!qcm_ps582_e_finite(v5067))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5068 = v5062 + p.normal4854.y; // %5068, F6152
    if ((!qcm_ps582_e_finite(v5068))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5069 = v5064 + p.normal4854.z; // %5069, F6153
    if ((!qcm_ps582_e_finite(v5069))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5081 = float3(v5067, v5068, v5069);
    } else if ((p.y_axis4975 == 1u)) {
    precise float v5072 = p.normal4854.x - v5062; // %5072, F6160
    if ((!qcm_ps582_e_finite(v5072))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5073 = v5065 * p.normal4854.y; // %5073, F6161
    if ((!qcm_ps582_e_finite(v5073))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5074 = v5064 + p.normal4854.z; // %5074, F6162
    if ((!qcm_ps582_e_finite(v5074))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5081 = float3(v5072, v5073, v5074);
    } else {
    precise float v5076 = v5062 + p.normal4854.x; // %5076, F6166
    if ((!qcm_ps582_e_finite(v5076))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5077 = v5064 + p.normal4854.y; // %5077, F6167
    if ((!qcm_ps582_e_finite(v5077))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5078 = v5065 * p.normal4854.z; // %5078, F6168
    if ((!qcm_ps582_e_finite(v5078))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5081 = float3(v5076, v5077, v5078);
    }
    r.intensity = a5060; r.normal = n5081; r.computed = 1u; return r;
}

qcm_ps582_rain_RivuletRequest qcm_ps582_rain_rivulet_request(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_Prelude pre, qcm_ps582_rain_Procedural drop) {
    qcm_ps582_rain_RivuletRequest r = (qcm_ps582_rain_RivuletRequest)0;
    r.issues = p.issues | pre.issues | drop.issues;
    if ((p.computed != 1u || pre.computed != 1u || drop.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((p.enabled != 1u || (p.flags4939 & 4u) == 0u)) { r.computed = 1u; return r; }
    precise float v5087 = pre.up4867 * 5.0; // %5087, F6181
    if ((!qcm_ps582_e_finite(v5087))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5088 = 3.5 - v5087; // %5088, F6182
    if ((!qcm_ps582_e_finite(v5088))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5089 = clamp(v5088, 0.0, 1.0); // %5089, F6183
    if ((!qcm_ps582_e_finite(v5089))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.tilt5089 = v5089;
    if ((!(v5089 > 0.0))) { r.computed = 1u; return r; }
    precise float v5092 = frac(p.uv4981.x); // %5092, F6188
    if ((!qcm_ps582_e_finite(v5092))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5093 = frac(p.uv4981.y); // %5093, F6189
    if ((!qcm_ps582_e_finite(v5093))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.uv = float2(v5092, v5093);
    r.ddx = float2(p.gradient4985, 0.0); r.ddy = r.ddx;
    r.required = 1u; r.computed = 1u; return r;
}
static const uint qcm_ps582_rain_OFFSET_WORDS[20] = {
    0x3ea66666u, 0x3f4e978du, 0x3f2f9db2u, 0x3e8a3d71u,
    0x3f77ced9u, 0x3f10624eu, 0x3e4ccccdu, 0x3f33b646u,
    0x3ed0e560u, 0x3f5fbe77u, 0x3f05e354u, 0x3e147ae1u,
    0x3f224dd3u, 0x3f7e76c9u, 0x3edcac08u, 0x3df3b646u,
    0x3f2dd2f2u, 0x3eb6c8b4u, 0x3f589375u, 0x3f14fdf4u};

qcm_ps582_rain_Procedural qcm_ps582_rain_rivulet_consume(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_Prelude pre, qcm_ps582_rain_RivuletRequest q,
    qcm_ps582_e_Vec3 sample5095, qcm_ps582_e_Vec2 scene647_yz,
    qcm_ps582_e_Gate same_sample_scope) {
    qcm_ps582_rain_Procedural r = (qcm_ps582_rain_Procedural)0;
    r.issues = p.issues | pre.issues | q.issues;
    if ((p.computed != 1u || pre.computed != 1u || q.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((q.required != 1u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_rain_vec3(sample5095) | qcm_ps582_rain_vec2(scene647_yz)
        | qcm_ps582_e_gate(same_sample_scope);
    if ((r.issues != 0u)) { return r; }
    precise float v5098 = sample5095.value.x * 2.0; // %5098, F6194
    if ((!qcm_ps582_e_finite(v5098))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5099 = sample5095.value.y * 2.0; // %5099, F6195
    if ((!qcm_ps582_e_finite(v5099))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5100 = v5098 + -1.0; // %5100, F6196
    if ((!qcm_ps582_e_finite(v5100))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5101 = v5099 + -1.0; // %5101, F6197
    if ((!qcm_ps582_e_finite(v5101))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5102 = dot(float2(v5100, v5101), float2(v5100, v5101)); // %5102, F6198
    if ((!qcm_ps582_e_finite(v5102))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5103 = 1.0 - v5102; // %5103, F6199
    if ((!qcm_ps582_e_finite(v5103))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5104 = clamp(v5103, 0.0, 1.0); // %5104, F6200
    if ((!qcm_ps582_e_finite(v5104))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5105 = sqrt(v5104); // %5105, F6201
    if ((!qcm_ps582_e_finite(v5105))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Defined non-tie finite reference domain. Exact Round_ne ties stay unsupported.
    if ((qcm_ps582_rain_round_tie(sample5095.value.z))) {
        r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED; return r;
    }
    precise float v5108 = round(sample5095.value.z); // %5108, F6204
    if ((!qcm_ps582_e_finite(v5108))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5109 = sample5095.value.z - v5108; // %5109, F6205
    if ((!qcm_ps582_e_finite(v5109))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5110 = v5109 * pre.amount4907; // %5110, F6206
    if ((!qcm_ps582_e_finite(v5110))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5111 = pre.amount4907 * asfloat(0x3e2e147bu); // %5111, F6207
    if ((!qcm_ps582_e_finite(v5111))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5112 = pre.amount4907 * asfloat(0x3f3ccccdu); // %5112, F6208
    if ((!qcm_ps582_e_finite(v5112))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5113 = v5110 + v5108; // %5113, F6209
    if ((!qcm_ps582_e_finite(v5113))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5114 = asfloat(0x3e4ccccdu) - v5111; // %5114, F6210
    if ((!qcm_ps582_e_finite(v5114))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5115 = 0.75 - v5112; // %5115, F6211
    if ((!qcm_ps582_e_finite(v5115))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5116 = p.uv4981.x * 0.25; // %5116, F6212
    if ((!qcm_ps582_e_finite(v5116))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5117 = v5116 + 1.0; // %5117, F6213
    if ((!qcm_ps582_e_finite(v5117))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5118 = frac(v5117); // %5118, F6214
    if ((!qcm_ps582_e_finite(v5118))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5119 = v5118 * 20.0; // %5119, F6215
    if ((!qcm_ps582_e_finite(v5119))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v5119 < 0.0 || v5119 >= 4294967296.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    uint v5120 = uint(v5119);
    if ((v5120 >= 20u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5122 = asfloat(qcm_ps582_rain_OFFSET_WORDS[v5120]);
    precise float v5123 = v5115 - v5114; // %5123, F6219
    if ((!qcm_ps582_e_finite(v5123))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5124 = v5122 * v5123; // %5124, F6220
    if ((!qcm_ps582_e_finite(v5124))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5125 = v5124 + v5114; // %5125, F6221
    if ((!qcm_ps582_e_finite(v5125))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5126 = p.position4853 * asfloat(0x3ccccccdu); // %5126, F6222
    if ((!qcm_ps582_e_finite(v5126))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5127 = v5126 * scene647_yz.value.y; // %5127, F6223
    if ((!qcm_ps582_e_finite(v5127))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5128 = v5127 * v5122; // %5128, F6224
    if ((!qcm_ps582_e_finite(v5128))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5129 = v5128 * v5125; // %5129, F6225
    if ((!qcm_ps582_e_finite(v5129))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5132 = v5129 + scene647_yz.value.x; // %5132, F6228
    if ((!qcm_ps582_e_finite(v5132))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5133 = frac(v5132); // %5133, F6229
    if ((!qcm_ps582_e_finite(v5133))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5134 = v5133 * asfloat(0x4e04ba5au); // %5134, F6230
    if ((!qcm_ps582_e_finite(v5134))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5135 = asfloat(0x4e7dfc4au) - v5134; // %5135, F6231
    if ((!qcm_ps582_e_finite(v5135))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v5135 < -2147483648.0 || v5135 >= 2147483648.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    int v5136 = int(v5135); // original fptosi, truncation only in explicit signed32 domain.
    precise float v5137 = asfloat(v5136);
    if ((!qcm_ps582_e_finite(v5137))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5138 = 1.0 - v5137; // %5138, F6234
    if ((!qcm_ps582_e_finite(v5138))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5139 = v5133 * asfloat(0x4d250b58u); // %5139, F6235
    if ((!qcm_ps582_e_finite(v5139))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5140 = asfloat(0x4e7dfc4au) - v5139; // %5140, F6236
    if ((!qcm_ps582_e_finite(v5140))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v5140 < -2147483648.0 || v5140 >= 2147483648.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    int v5141 = int(v5140);
    precise float v5142 = asfloat(v5141);
    if ((!qcm_ps582_e_finite(v5142))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5143 = v5142 * asfloat(0x40047ae1u); // %5143, F6239
    if ((!qcm_ps582_e_finite(v5143))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5144 = v5143 * v5138; // %5144, F6240
    if ((!qcm_ps582_e_finite(v5144))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5145 = max(v5144, 0.0); // %5145, F6241
    if ((!qcm_ps582_e_finite(v5145))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5146 = min(v5145, 1.0); // %5146, F6242
    if ((!qcm_ps582_e_finite(v5146))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5147 = abs(v5105); // %5147, F6243
    if ((!qcm_ps582_e_finite(v5147))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    float3 n5162 = (float3)0;
    if ((p.x_axis4973 == 1u)) {
    precise float v5149 = v5147 * p.normal4854.x; // %5149, F6247
    if ((!qcm_ps582_e_finite(v5149))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5150 = v5100 + p.normal4854.y; // %5150, F6248
    if ((!qcm_ps582_e_finite(v5150))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5151 = v5101 + p.normal4854.z; // %5151, F6249
    if ((!qcm_ps582_e_finite(v5151))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5162 = float3(v5149, v5150, v5151);
    } else if ((p.y_axis4975 == 1u)) {
    precise float v5154 = p.normal4854.x - v5100; // %5154, F6256
    if ((!qcm_ps582_e_finite(v5154))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5155 = v5147 * p.normal4854.y; // %5155, F6257
    if ((!qcm_ps582_e_finite(v5155))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5156 = v5101 + p.normal4854.z; // %5156, F6258
    if ((!qcm_ps582_e_finite(v5156))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5162 = float3(v5154, v5155, v5156);
    } else {
    precise float v5158 = v5100 + p.normal4854.x; // %5158, F6262
    if ((!qcm_ps582_e_finite(v5158))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5159 = v5101 + p.normal4854.y; // %5159, F6263
    if ((!qcm_ps582_e_finite(v5159))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5160 = v5147 * p.normal4854.z; // %5160, F6264
    if ((!qcm_ps582_e_finite(v5160))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5162 = float3(v5158, v5159, v5160);
    }
    precise float v5165 = v5113 * q.tilt5089; // %5165, F6271
    if ((!qcm_ps582_e_finite(v5165))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5166 = v5165 * v5146; // %5166, F6272
    if ((!qcm_ps582_e_finite(v5166))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.intensity = v5166; r.normal = n5162; r.computed = 1u; return r;
}

qcm_ps582_rain_Result qcm_ps582_rain_finish(qcm_ps582_rain_Prelude pre, qcm_ps582_rain_Effects e,
    qcm_ps582_rain_Plane p, qcm_ps582_rain_Procedural drop,
    qcm_ps582_rain_Procedural rivulet, qcm_ps582_e_Vec2 scene651_zw,
    qcm_ps582_rain_Basis basis) {
    qcm_ps582_rain_Result r = (qcm_ps582_rain_Result)0;
    r.issues = pre.issues;
    if ((pre.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.rain_active = pre.rain_executed;
    if ((pre.rain_executed != 1u)) { r.computed = 1u; return r; }
    r.original_view_dot4864 = pre.view_dot4864; r.one_minus_mask4865 = pre.inverse_mask4865;
    r.s_cubic_complement4878 = pre.micro_complement4878; r.amount4907 = pre.amount4907;
    r.distance_fade4931 = pre.fade4931; r.mask_max4933 = pre.mask4933;
    r.normal5272 = pre.normal4854;
    r.issues = e.issues | p.issues;
    if ((e.computed != 1u || p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // The original4930 far and4937 nonpositive-strength branches go straight to their phis.
    if ((pre.near4936 != 1u || e.enabled4953 != 1u)) { r.computed = 1u; return r; }
    r.issues = drop.issues | rivulet.issues;
    if ((drop.computed != 1u || rivulet.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.qualified_cut = drop.qualified_cut;
    r.issues = qcm_ps582_rain_vec2(scene651_zw) | qcm_ps582_rain_vec4(basis.quaternion4857)
        | qcm_ps582_rain_vec3(basis.object_tangent60) | qcm_ps582_rain_vec3(basis.object_bitangent291)
        | qcm_ps582_rain_vec3(basis.object_normal279) | qcm_ps582_rain_vec3(basis.world_normal204)
        | qcm_ps582_rain_vec3(basis.world_tangent2676) | qcm_ps582_rain_vec3(basis.world_bitangent2679)
        | qcm_ps582_e_gate(basis.same_source_scope);
    if ((r.issues != 0u)) { return r; }
    precise float v5175 = scene651_zw.value.x * rivulet.intensity; // %5175, F6283
    if ((!qcm_ps582_e_finite(v5175))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5176 = v5175 + scene651_zw.value.y; // %5176, F6284
    if ((!qcm_ps582_e_finite(v5176))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5177 = clamp(v5176, 0.0, 1.0); // %5177, F6285
    if ((!qcm_ps582_e_finite(v5177))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5178 = v5177 * v5177; // %5178, F6286
    if ((!qcm_ps582_e_finite(v5178))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5179 = v5177 * 2.0; // %5179, F6287
    if ((!qcm_ps582_e_finite(v5179))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5180 = 3.0 - v5179; // %5180, F6288
    if ((!qcm_ps582_e_finite(v5180))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5181 = v5178 * v5180; // %5181, F6289
    if ((!qcm_ps582_e_finite(v5181))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5182 = rivulet.intensity - drop.intensity; // %5182, F6290
    if ((!qcm_ps582_e_finite(v5182))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5183 = v5181 * v5182; // %5183, F6291
    if ((!qcm_ps582_e_finite(v5183))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5184 = v5183 + drop.intensity; // %5184, F6292
    if ((!qcm_ps582_e_finite(v5184))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5185 = rivulet.normal.x - drop.normal.x; // %5185, F6293
    if ((!qcm_ps582_e_finite(v5185))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5186 = rivulet.normal.y - drop.normal.y; // %5186, F6294
    if ((!qcm_ps582_e_finite(v5186))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5187 = rivulet.normal.z - drop.normal.z; // %5187, F6295
    if ((!qcm_ps582_e_finite(v5187))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5188 = v5181 * v5185; // %5188, F6296
    if ((!qcm_ps582_e_finite(v5188))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5189 = v5181 * v5186; // %5189, F6297
    if ((!qcm_ps582_e_finite(v5189))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5190 = v5181 * v5187; // %5190, F6298
    if ((!qcm_ps582_e_finite(v5190))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5191 = clamp(v5184, 0.0, 1.0); // %5191, F6299
    if ((!qcm_ps582_e_finite(v5191))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5192 = v5191 * e.strength4952; // %5192, F6300
    if ((!qcm_ps582_e_finite(v5192))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5193 = clamp(v5192, 0.0, 1.0); // %5193, F6301
    if ((!qcm_ps582_e_finite(v5193))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5194 = drop.normal.x - pre.normal4854.x; // %5194, F6302
    if ((!qcm_ps582_e_finite(v5194))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5195 = v5194 + v5188; // %5195, F6303
    if ((!qcm_ps582_e_finite(v5195))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5196 = drop.normal.y - pre.normal4854.y; // %5196, F6304
    if ((!qcm_ps582_e_finite(v5196))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5197 = v5196 + v5189; // %5197, F6305
    if ((!qcm_ps582_e_finite(v5197))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5198 = drop.normal.z - pre.normal4854.z; // %5198, F6306
    if ((!qcm_ps582_e_finite(v5198))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5199 = v5198 + v5190; // %5199, F6307
    if ((!qcm_ps582_e_finite(v5199))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5200 = v5195 * v5193; // %5200, F6308
    if ((!qcm_ps582_e_finite(v5200))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5201 = v5197 * v5193; // %5201, F6309
    if ((!qcm_ps582_e_finite(v5201))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5202 = v5199 * v5193; // %5202, F6310
    if ((!qcm_ps582_e_finite(v5202))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5203 = v5200 + pre.normal4854.x; // %5203, F6311
    if ((!qcm_ps582_e_finite(v5203))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5204 = v5201 + pre.normal4854.y; // %5204, F6312
    if ((!qcm_ps582_e_finite(v5204))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5205 = v5202 + pre.normal4854.z; // %5205, F6313
    if ((!qcm_ps582_e_finite(v5205))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5206 = dot(float3(v5203, v5204, v5205), float3(v5203, v5204, v5205)); // %5206, F6314
    if ((!qcm_ps582_e_finite(v5206))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v5206 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5207 = rsqrt(v5206); // %5207, F6315
    if ((!qcm_ps582_e_finite(v5207))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5208 = v5203 * v5207; // %5208, F6316
    if ((!qcm_ps582_e_finite(v5208))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5209 = v5204 * v5207; // %5209, F6317
    if ((!qcm_ps582_e_finite(v5209))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5210 = v5205 * v5207; // %5210, F6318
    if ((!qcm_ps582_e_finite(v5210))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5211 = v5210 * basis.quaternion4857.value.y; // %5211, F6319
    if ((!qcm_ps582_e_finite(v5211))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5212 = v5209 * basis.quaternion4857.value.z; // %5212, F6320
    if ((!qcm_ps582_e_finite(v5212))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5213 = v5211 - v5212; // %5213, F6321
    if ((!qcm_ps582_e_finite(v5213))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5214 = v5208 * basis.quaternion4857.value.z; // %5214, F6322
    if ((!qcm_ps582_e_finite(v5214))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5215 = v5210 * basis.quaternion4857.value.x; // %5215, F6323
    if ((!qcm_ps582_e_finite(v5215))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5216 = v5214 - v5215; // %5216, F6324
    if ((!qcm_ps582_e_finite(v5216))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5217 = v5209 * basis.quaternion4857.value.x; // %5217, F6325
    if ((!qcm_ps582_e_finite(v5217))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5218 = v5208 * basis.quaternion4857.value.y; // %5218, F6326
    if ((!qcm_ps582_e_finite(v5218))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5219 = v5217 - v5218; // %5219, F6327
    if ((!qcm_ps582_e_finite(v5219))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5220 = v5213 * 2.0; // %5220, F6328
    if ((!qcm_ps582_e_finite(v5220))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5221 = v5216 * 2.0; // %5221, F6329
    if ((!qcm_ps582_e_finite(v5221))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5222 = v5219 * 2.0; // %5222, F6330
    if ((!qcm_ps582_e_finite(v5222))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5223 = v5220 * basis.quaternion4857.value.w; // %5223, F6331
    if ((!qcm_ps582_e_finite(v5223))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5224 = v5221 * basis.quaternion4857.value.w; // %5224, F6332
    if ((!qcm_ps582_e_finite(v5224))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5225 = v5222 * basis.quaternion4857.value.w; // %5225, F6333
    if ((!qcm_ps582_e_finite(v5225))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5226 = v5208 - v5223; // %5226, F6334
    if ((!qcm_ps582_e_finite(v5226))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5227 = v5209 - v5224; // %5227, F6335
    if ((!qcm_ps582_e_finite(v5227))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5228 = v5210 - v5225; // %5228, F6336
    if ((!qcm_ps582_e_finite(v5228))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5229 = v5222 * basis.quaternion4857.value.y; // %5229, F6337
    if ((!qcm_ps582_e_finite(v5229))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5230 = v5221 * basis.quaternion4857.value.z; // %5230, F6338
    if ((!qcm_ps582_e_finite(v5230))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5231 = v5229 - v5230; // %5231, F6339
    if ((!qcm_ps582_e_finite(v5231))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5232 = v5220 * basis.quaternion4857.value.z; // %5232, F6340
    if ((!qcm_ps582_e_finite(v5232))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5233 = v5222 * basis.quaternion4857.value.x; // %5233, F6341
    if ((!qcm_ps582_e_finite(v5233))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5234 = v5232 - v5233; // %5234, F6342
    if ((!qcm_ps582_e_finite(v5234))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5235 = v5221 * basis.quaternion4857.value.x; // %5235, F6343
    if ((!qcm_ps582_e_finite(v5235))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5236 = v5220 * basis.quaternion4857.value.y; // %5236, F6344
    if ((!qcm_ps582_e_finite(v5236))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5237 = v5235 - v5236; // %5237, F6345
    if ((!qcm_ps582_e_finite(v5237))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5238 = v5226 + v5231; // %5238, F6346
    if ((!qcm_ps582_e_finite(v5238))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5239 = v5227 + v5234; // %5239, F6347
    if ((!qcm_ps582_e_finite(v5239))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5240 = v5228 + v5237; // %5240, F6348
    if ((!qcm_ps582_e_finite(v5240))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5241 = v5238 * basis.object_tangent60.value.x; // %5241, F6349
    if ((!qcm_ps582_e_finite(v5241))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5242 = mad(basis.object_tangent60.value.y, v5239, v5241); // %5242, F6350
    if ((!qcm_ps582_e_finite(v5242))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5243 = mad(basis.object_tangent60.value.z, v5240, v5242); // %5243, F6351
    if ((!qcm_ps582_e_finite(v5243))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5244 = v5238 * basis.object_bitangent291.value.x; // %5244, F6352
    if ((!qcm_ps582_e_finite(v5244))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5245 = mad(basis.object_bitangent291.value.y, v5239, v5244); // %5245, F6353
    if ((!qcm_ps582_e_finite(v5245))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5246 = mad(basis.object_bitangent291.value.z, v5240, v5245); // %5246, F6354
    if ((!qcm_ps582_e_finite(v5246))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5247 = v5238 * basis.object_normal279.value.x; // %5247, F6355
    if ((!qcm_ps582_e_finite(v5247))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5248 = mad(basis.object_normal279.value.y, v5239, v5247); // %5248, F6356
    if ((!qcm_ps582_e_finite(v5248))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5249 = mad(basis.object_normal279.value.z, v5240, v5248); // %5249, F6357
    if ((!qcm_ps582_e_finite(v5249))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5250 = v5249 * basis.world_normal204.value.x; // %5250, F6358
    if ((!qcm_ps582_e_finite(v5250))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5251 = v5249 * basis.world_normal204.value.y; // %5251, F6359
    if ((!qcm_ps582_e_finite(v5251))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5252 = v5249 * basis.world_normal204.value.z; // %5252, F6360
    if ((!qcm_ps582_e_finite(v5252))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5253 = v5243 * basis.world_tangent2676.value.x; // %5253, F6361
    if ((!qcm_ps582_e_finite(v5253))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5254 = v5243 * basis.world_tangent2676.value.y; // %5254, F6362
    if ((!qcm_ps582_e_finite(v5254))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5255 = v5243 * basis.world_tangent2676.value.z; // %5255, F6363
    if ((!qcm_ps582_e_finite(v5255))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5256 = v5246 * basis.world_bitangent2679.value.x; // %5256, F6364
    if ((!qcm_ps582_e_finite(v5256))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5257 = v5246 * basis.world_bitangent2679.value.y; // %5257, F6365
    if ((!qcm_ps582_e_finite(v5257))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5258 = v5246 * basis.world_bitangent2679.value.z; // %5258, F6366
    if ((!qcm_ps582_e_finite(v5258))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5259 = v5256 + v5253; // %5259, F6367
    if ((!qcm_ps582_e_finite(v5259))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5260 = v5259 + v5250; // %5260, F6368
    if ((!qcm_ps582_e_finite(v5260))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5261 = v5257 + v5254; // %5261, F6369
    if ((!qcm_ps582_e_finite(v5261))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5262 = v5261 + v5251; // %5262, F6370
    if ((!qcm_ps582_e_finite(v5262))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5263 = v5258 + v5255; // %5263, F6371
    if ((!qcm_ps582_e_finite(v5263))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5264 = v5263 + v5252; // %5264, F6372
    if ((!qcm_ps582_e_finite(v5264))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5270 = max(0.0, v5193); // %5270, F6380
    if ((!qcm_ps582_e_finite(v5270))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.normal5272 = float3(v5260, v5262, v5264);
    r.weight5275 = v5270; r.computed = 1u; return r;
}
