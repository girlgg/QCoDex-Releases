// Complete value records and forward-used function declarations.
struct qcm_Rare1aPClass {
    uint scene24x; bool class828; uint flags855; uint computed; uint issues;
};
struct qcm_Rare1aPostLayer {
    float3 c3999; float3 additive4002; float3 mfp4005; float3 tx4008; float3 normal4011;
    float s4014; float coverage4015; float g4016; float thickness4017; float film4018; float amount4019;
    float modifier4020; float extra4021; float opacity4022; float other4023; float mask4024;
    // Separate earlier actual producer outputs, not editable completion parameters.
    float extra2879; float other2844; float other2845; uint computed; uint issues;
};
struct qcm_Rare1aPResponse {
    qcm_Rare1aPostLayer source; qcm_Rare1aPClass class_state;
    float metal_excess4025; float3 f04043; float g4046; float3 cd4137; float3 mfp4141; float3 tx4120;
    uint computed; uint issues;
};
struct qcm_Rare1aPDryPlan {
    uint frame_word4145; uint instance_word190; uint instance200; uint class4184; float mask4185;
    float field4266; uint2 field_words4267; uint computed; uint issues;
};
struct qcm_Rare1aPDryGeometry {
    float3 position4273; uint computed; uint issues;
};
struct qcm_Rare1aPFirstNormal {
    float3 normal3137; float3 raw_front253; float3 bitangent265; uint computed; uint issues;
};
struct qcm_Rare1aPFirstLayer {
    float3 c3057; float3 additive3098; float3 mfp2821; float3 tx2827;
    float s2833; float coverage3083; float g2835; float thickness2836; float film2838; float amount2840;
    float modifier2841; float extra2842; float opacity2981; float other2991; float mask2912;
    float extra2879; float other2844; float other2845; uint computed; uint issues;
};
struct qcm_Rare1aPSinglePlan {
    uint instance_word189; uint instance199; uint layer_marker3187; bool fold3188; uint computed; uint issues;
};
struct qcm_Rare1aPDryFinal {
    qcm_Rare1aPostLayer source;
    float3 f05965; float3 normal5968; float3 cd5971; float g5974;
    float thickness5975; float film5976; float amount5977; float modifier5978;
    float3 mfp5394; float3 tx5397; float extra5403; float other5404; float other5405;
    float3 object_normal5406; float3 object_position5409; float4 quaternion5412; float weather5416;
    float3 position4273; float3 object_dx4276; float3 object_dy4279; float2 uv_min4286;
    uint classification4184; uint computed; uint issues;
};
qcm_Rare1aPFirstNormal qcm_rare1a_p_first_normal(float2 xy2816, float3 raw_normal116, float4 raw_tangent112, bool front_facing, uint raw_r8y, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate local_normal_gate, qcm_Rare1aEGate raw_gate);
qcm_Rare1aPSinglePlan qcm_rare1a_p_single_plan(uint raw_r8x, uint instance_word189, float camera5x, uint scene248z, qcm_Rare1aEGate raw_gate, qcm_Rare1aEGate instance_gate, qcm_Rare1aEGate camera_gate, qcm_Rare1aEGate scene_gate);
qcm_Rare1aPostLayer qcm_rare1a_p_single_phi(qcm_Rare1aPFirstLayer first, qcm_Rare1aPFirstNormal n, qcm_Rare1aPSinglePlan plan);
qcm_Rare1aPClass qcm_rare1a_p_class(uint scene24x, float camera5x, float sh_red108, qcm_Rare1aEGate scene_gate, qcm_Rare1aEGate camera_gate, qcm_Rare1aEGate sh_gate);
qcm_Rare1aPResponse qcm_rare1a_p_response(qcm_Rare1aPostLayer p, qcm_Rare1aPClass c, uint4 raw_r8, uint scene24x, qcm_Rare1aEGate producer_gate, qcm_Rare1aEGate raw_gate);
qcm_Rare1aPDryPlan qcm_rare1a_p_dry_plan(uint frame_word4145, uint instance_word190, qcm_Rare1aPClass c, qcm_Rare1aEGate frame_gate, qcm_Rare1aEGate instance_gate);
qcm_Rare1aPDryGeometry qcm_rare1a_p_dry_geometry(float3 camera6xyz, float3 relative323, qcm_Rare1aEGate camera_gate, qcm_Rare1aEGate geometry_gate);
qcm_Rare1aPDryFinal qcm_rare1a_p_dry_finish(qcm_Rare1aPResponse p, qcm_Rare1aPDryPlan plan, qcm_Rare1aPDryGeometry geom, float3 object_normal326, float3 object_position86, float3 dx4276, float3 dy4279, float2 uv_dy4282, float2 uv_dx4284, qcm_Rare1aEGate quad_gate, qcm_Rare1aEGate geometry_gate);
// requires: qcm_rare1a_energy_transport
// Private bounded Own PS1a6636 post-layer/dry-phi source reference.
// Dependency: exact qcm_rare1a_energy_transport finite/gate APIs, unchanged.
// No entry, editable finished carrier, native runtime/quad or whole Lit claim.






// This packet is private output of the original first-layer operations, not a public input schema.
// Its producer must own the C/Side/Tx/E/sample/instance operations and their computed qualification.



// Own F592..607 and F3921..3959. xy2816 is the original evaluated first-loop local N packet,
// not generic mapped/world N and not a user-editable completed normal. Raw geometry is an
// explicitly labelled preview primitive cut; it does not grant original sample-frequency VS equivalence.
qcm_Rare1aPFirstNormal qcm_rare1a_p_first_normal(float2 xy2816, float3 raw_normal116, float4 raw_tangent112, bool front_facing, uint raw_r8y, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate local_normal_gate, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aPFirstNormal r = (qcm_Rare1aPFirstNormal)0;
    r.issues=qcm_rare1a_e_gate(geometry_gate,1u)|qcm_rare1a_e_gate(local_normal_gate,1u)|qcm_rare1a_e_gate(raw_gate,2u);
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite2(xy2816)||!qcm_rare1a_e_finite3(raw_normal116)
        ||!qcm_rare1a_e_finite3(raw_tangent112.xyz)||!qcm_rare1a_e_finite(raw_tangent112.w)) {r.issues=4u;return r;}
    precise float v112 = raw_tangent112.x;precise float v113 = raw_tangent112.y;precise float v114 = raw_tangent112.z;precise float v115 = raw_tangent112.w;
    precise float v116 = raw_normal116.x;precise float v117 = raw_normal116.y;precise float v118 = raw_normal116.z;
    precise float v252 = select(front_facing, 1.0, -1.0); // F592
    precise float v253 = v116 * v252;precise float v254 = v117 * v252;precise float v255 = v118 * v252; // F593..595
    precise float v256 = v117 * v114;precise float v257 = v118 * v113;precise float v258 = v256 - v257; // F596..598
    precise float v259 = v118 * v112;precise float v260 = v116 * v114;precise float v261 = v259 - v260; // F599..601
    precise float v262 = v116 * v113;precise float v263 = v117 * v112;precise float v264 = v262 - v263; // F602..604
    precise float v265 = v258 * v115;precise float v266 = v261 * v115;precise float v267 = v264 * v115; // F605..607
    precise float v2816 = xy2816.x;precise float v2817 = xy2816.y;
    precise float v3101 = dot(float2(v2816, v2817),float2(v2816, v2817)); // F3921
    precise float v3102 = v3101 * 0.6000000238418579; // F3922
    precise float v3103 = 1.0 - v3102; // F3923
    precise float v3104 = dot(float3(v2816, v2817, v3103),float3(v2816, v2817, v3103)); // F3924
    if (!qcm_rare1a_e_finite(v3101)||!qcm_rare1a_e_finite(v3102)||!qcm_rare1a_e_finite(v3103)||!qcm_rare1a_e_finite(v3104)
        ||!qcm_rare1a_e_finite3(float3(v253, v254, v255))||!qcm_rare1a_e_finite3(float3(v265, v266, v267))) {r.issues=4u;return r;}
    if (v3104<=0.0) {r.issues=8u;return r;}
    precise float v3105 = rsqrt(v3104); // F3925
    precise float v3106 = v3105 * v2816;precise float v3107 = v3105 * v2817;precise float v3108 = v3103 * v3105; // F3926..3928
    uint v3109 = raw_r8y & 4096u;bool v3110 = v3109 != 0u;bool v3111 = v252 < 0.0;bool v3112 = v3111 && v3110; // F3929..3932
    precise float v3113 = select(v3112, -1.0, 1.0); // F3933
    precise float v3114 = v3113 * v112;precise float v3115 = v3113 * v113;precise float v3116 = v3113 * v114; // F3934..3936
    precise float v3117 = v3113 * v265;precise float v3118 = v3113 * v266;precise float v3119 = v3113 * v267; // F3937..3939
    precise float v3120 = v3108 * v253;precise float v3121 = v3108 * v254;precise float v3122 = v3108 * v255; // F3940..3942
    precise float v3123 = v3106 * v3114;precise float v3124 = v3106 * v3115;precise float v3125 = v3106 * v3116; // F3943..3945
    precise float v3126 = v3123 + v3120;precise float v3127 = v3124 + v3121;precise float v3128 = v3125 + v3122; // F3946..3948
    precise float v3129 = v3107 * v3117;precise float v3130 = v3107 * v3118;precise float v3131 = v3107 * v3119; // F3949..3951
    precise float v3132 = v3126 + v3129;precise float v3133 = v3127 + v3130;precise float v3134 = v3128 + v3131; // F3952..3954
    precise float v3135 = dot(float3(v3132, v3133, v3134),float3(v3132, v3133, v3134)); // F3955
    if (!qcm_rare1a_e_finite(v3105)||!qcm_rare1a_e_finite3(float3(v3106, v3107, v3108))
        ||!qcm_rare1a_e_finite3(float3(v3114, v3115, v3116))||!qcm_rare1a_e_finite3(float3(v3117, v3118, v3119))
        ||!qcm_rare1a_e_finite3(float3(v3120, v3121, v3122))||!qcm_rare1a_e_finite3(float3(v3123, v3124, v3125))
        ||!qcm_rare1a_e_finite3(float3(v3126, v3127, v3128))||!qcm_rare1a_e_finite3(float3(v3129, v3130, v3131))
        ||!qcm_rare1a_e_finite3(float3(v3132, v3133, v3134))||!qcm_rare1a_e_finite(v3135)) {r.issues=4u;return r;}
    if (v3135<=0.0) {r.issues=8u;return r;}
    precise float v3136 = rsqrt(v3135); // F3956
    precise float v3137 = v3132 * v3136;precise float v3138 = v3133 * v3136;precise float v3139 = v3134 * v3136; // F3957..3959
    if (!qcm_rare1a_e_finite(v3136)||!qcm_rare1a_e_finite3(float3(v3137, v3138, v3139))) {r.issues=4u;return r;}
    r.normal3137=float3(v3137, v3138, v3139);r.raw_front253=float3(v253, v254, v255);
    r.bitangent265=float3(v265, v266, v267);r.computed=1u;return r;
}
// F3960..4029. Actual38 raw bit29/30 are clear, so the original camera/scene prelude is mandatory;
// sentinel word189 selects the original no-later-fold arm, independently of word190/global sentinel.
qcm_Rare1aPSinglePlan qcm_rare1a_p_single_plan(uint raw_r8x, uint instance_word189, float camera5x, uint scene248z, qcm_Rare1aEGate raw_gate, qcm_Rare1aEGate instance_gate, qcm_Rare1aEGate camera_gate, qcm_Rare1aEGate scene_gate) {
    qcm_Rare1aPSinglePlan r = (qcm_Rare1aPSinglePlan)0;r.instance_word189=instance_word189;
    r.issues=qcm_rare1a_e_gate(raw_gate,2u)|qcm_rare1a_e_gate(instance_gate,1u)
        |qcm_rare1a_e_gate(camera_gate,1u)|qcm_rare1a_e_gate(scene_gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(camera5x)) {r.issues=4u;return r;}
    uint v199 = instance_word189 & 65535u; // F535
    uint v3140 = raw_r8x & 536870912u;bool v3141 = v3140 == 0u; // F3960..3961
    if (!v3141) {r.issues=16u;return r;} // unselected actual38 alternative bypass path remains explicit.
    bool v3145 = camera5x != 0.0; // F3967
    bool v3148 = scene248z != 0u; // F3970
    bool v3149 = v3145 && v3148; // F3971
    bool v3150 = v199 != 65535u; // F3972
    uint v3151 = raw_r8x & 1073741824u;bool v3152 = v3151 == 0u; // F3973..3974
    if (!v3152) {r.issues=16u;return r;} // R18 implicit sample/descriptor producer mandatory when requested.
    bool v3182 = true; // F4020 original incoming3142, no R18 request.
    uint v3183 = uint(v3182); // F4021
    bool v3184 = v3149 || v3182; // F4022
    bool v3185 = v3150 && v3184; // F4023
    uint v3187 = v3183;bool v3188 = v3185; // F4027..4028 incoming3181
    if (v3188) {r.issues=16u;return r;} // original later instance fold requires its real producer, not forced off.
    r.instance199=v199;r.layer_marker3187=v3187;r.fold3188=v3188;r.computed=1u;return r;
}
// Complete 3999..4024 phi projection on the original predecessor3186. Computed packets are never UI values.
qcm_Rare1aPostLayer qcm_rare1a_p_single_phi(qcm_Rare1aPFirstLayer first, qcm_Rare1aPFirstNormal n, qcm_Rare1aPSinglePlan plan) {
    qcm_Rare1aPostLayer r = (qcm_Rare1aPostLayer)0;r.issues=first.issues|n.issues|plan.issues;
    if (first.computed!=1u||n.computed!=1u||plan.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if (plan.fold3188||plan.instance199!=65535u) {r.issues=16u;return r;}
    r.c3999=first.c3057;r.additive4002=first.additive3098;r.mfp4005=first.mfp2821;r.tx4008=first.tx2827;
    r.normal4011=n.normal3137;r.s4014=first.s2833;r.coverage4015=first.coverage3083;r.g4016=first.g2835;
    r.thickness4017=first.thickness2836;r.film4018=first.film2838;r.amount4019=first.amount2840;
    r.modifier4020=first.modifier2841;r.extra4021=first.extra2842;r.opacity4022=first.opacity2981;
    r.other4023=first.other2991;r.mask4024=first.mask2912;
    r.extra2879=first.extra2879;r.other2844=first.other2844;r.other2845=first.other2845;
    r.computed=1u;return r;
}
// Own F608 and F1186..1222/F1253. Only the original no-t81-request class branch is implemented.
// SH_RED.x and camera5.x are labelled original primitive semantics; neither is completed irradiance RGB.
qcm_Rare1aPClass qcm_rare1a_p_class(uint scene24x, float camera5x, float sh_red108, qcm_Rare1aEGate scene_gate, qcm_Rare1aEGate camera_gate, qcm_Rare1aEGate sh_gate) {
    qcm_Rare1aPClass r = (qcm_Rare1aPClass)0;r.scene24x=scene24x;
    r.issues=qcm_rare1a_e_gate(scene_gate,1u)|qcm_rare1a_e_gate(camera_gate,1u)|qcm_rare1a_e_gate(sh_gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(camera5x)||!qcm_rare1a_e_finite(sh_red108)) {r.issues=4u;return r;}
    bool v268 = sh_red108 <= -0.0; // F608
    bool v801 = camera5x != 0.0; // F1188
    uint v802 = select(v801, 64u, 0u); // F1189
    uint v803 = v802 | 256u; // F1190
    uint v804 = select(v268, v803, v802); // F1191
    uint v808 = scene24x & 12u; // F1195
    bool v809 = v808 == 4u; // F1196
    uint v810 = scene24x & 3u; // F1197
    bool v811 = v810 != 0u; // F1198
    bool v812 = v809 && v811; // F1199
    if (v812) {r.issues=16u;return r;} // original F1200→813 needs actual t81 sample/scene348.
    bool v825 = v808 != 4u; // F1216
    bool v826 = v825 && v811; // F1217
    bool v828 = v826; // F1221: actual incoming arm824, not a supplied class result.
    uint v829 = uint(v828); // F1222
    uint v855 = v829 | v804; // F1253
    r.class828=v828;r.flags855=v855;r.computed=1u;return r;
}
// Own F4947..5081. The 26-scalar incoming phi packet is produced by the actual post-layer graph.
// No generic normal/gloss/C or editable post-wet fields can qualify this packet.
qcm_Rare1aPResponse qcm_rare1a_p_response(qcm_Rare1aPostLayer p, qcm_Rare1aPClass c, uint4 raw_r8, uint scene24x, qcm_Rare1aEGate producer_gate, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aPResponse r = (qcm_Rare1aPResponse)0;r.source=p;r.class_state=c;
    r.issues=p.issues|c.issues|qcm_rare1a_e_gate(producer_gate,1u)|qcm_rare1a_e_gate(raw_gate,2u);
    if (p.computed!=1u||c.computed!=1u) {r.issues|=1u;}
    if (c.scene24x!=scene24x) {r.issues|=2u;}
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(p.c3999)||!qcm_rare1a_e_finite3(p.additive4002)||!qcm_rare1a_e_finite3(p.mfp4005)
        ||!qcm_rare1a_e_finite3(p.tx4008)||!qcm_rare1a_e_finite3(p.normal4011)
        ||!qcm_rare1a_e_finite(p.s4014)||!qcm_rare1a_e_finite(p.coverage4015)||!qcm_rare1a_e_finite(p.g4016)
        ||!qcm_rare1a_e_finite(p.thickness4017)||!qcm_rare1a_e_finite(p.film4018)||!qcm_rare1a_e_finite(p.amount4019)
        ||!qcm_rare1a_e_finite(p.modifier4020)||!qcm_rare1a_e_finite(p.extra4021)||!qcm_rare1a_e_finite(p.opacity4022)
        ||!qcm_rare1a_e_finite(p.other4023)||!qcm_rare1a_e_finite(p.mask4024)||!qcm_rare1a_e_finite(p.extra2879)
        ||!qcm_rare1a_e_finite(p.other2844)||!qcm_rare1a_e_finite(p.other2845)) {r.issues=4u;return r;}
    precise float v3999 = p.c3999.x;precise float v4000 = p.c3999.y;precise float v4001 = p.c3999.z;precise float v4014 = p.s4014;precise float v4016 = p.g4016;
    precise float v4005 = p.mfp4005.x;precise float v4006 = p.mfp4005.y;precise float v4007 = p.mfp4005.z;precise float v2879 = p.extra2879;
    precise float v4025 = v4014 + -0.10000000149011612; // F4947
    precise float v4026 = clamp(v4025,0.0,1.0); // F4948
    precise float v4027 = v4026 * 1.1111111640930176; // F4949
    precise float v4028 = min(v4014,0.10000000149011612); // F4950
    precise float v4029 = 1.0 - v4027; // F4951
    precise float v4030 = clamp(v4029,0.0,1.0); // F4952
    precise float v4031 = v4030 * v3999; // F4953
    precise float v4032 = v4030 * v4000; // F4954
    precise float v4033 = v4030 * v4001; // F4955
    precise float v4034 = clamp(v4031,0.0,1.0); // F4956
    precise float v4035 = clamp(v4032,0.0,1.0); // F4957
    precise float v4036 = clamp(v4033,0.0,1.0); // F4958
    precise float v4037 = v4027 * v3999; // F4959
    precise float v4038 = v4027 * v4000; // F4960
    precise float v4039 = v4027 * v4001; // F4961
    precise float v4040 = v4037 + v4028; // F4962
    precise float v4041 = v4038 + v4028; // F4963
    precise float v4042 = v4039 + v4028; // F4964
    precise float v4043 = clamp(v4040,0.0,1.0); // F4965
    precise float v4044 = clamp(v4041,0.0,1.0); // F4966
    precise float v4045 = clamp(v4042,0.0,1.0); // F4967
    precise float v4046 = clamp(v4016,0.0,1.0); // F4968
    if (!qcm_rare1a_e_finite(v4025)||!qcm_rare1a_e_finite(v4027)||!qcm_rare1a_e_finite(v4029)
        ||!qcm_rare1a_e_finite(v4031)||!qcm_rare1a_e_finite(v4032)||!qcm_rare1a_e_finite(v4033)
        ||!qcm_rare1a_e_finite(v4037)||!qcm_rare1a_e_finite(v4038)||!qcm_rare1a_e_finite(v4039)
        ||!qcm_rare1a_e_finite(v4040)||!qcm_rare1a_e_finite(v4041)||!qcm_rare1a_e_finite(v4042)) {r.issues=4u;return r;}
    uint v4049 = raw_r8.x & 131072u; // F4971
    bool v4050 = v4049 == 0u; // F4972
    precise float3 mfp4068 = p.mfp4005;
    if (!v4050) {
        precise float v4052 = max(v4035,v4036); // F4976
        precise float v4053 = max(v4034,v4052); // F4977
        bool v4054 = v4053 > 0.0; // F4978
        precise float v4060 = 0.0;
        if (v4054) {
            int v4056 = asint(v4053); // F4982
            // Positive saturated Cd gives 0<bits<=0x3f800000, so this original nsw subtraction fits int.
            int v4057 = 2129859010 - v4056; // F4983
            precise float v4058 = asfloat(v4057); // F4984
            if (!qcm_rare1a_e_finite(v4058)) {r.issues=4u;return r;}
            v4060=v4058; // F4988: actual incoming arm4055.
        }
        precise float v4061 = v4034 * v4005; // F4989
        precise float v4062 = v4035 * v4006; // F4990
        precise float v4063 = v4036 * v4007; // F4991
        precise float v4064 = v4061 * v4060; // F4992
        precise float v4065 = v4062 * v4060; // F4993
        precise float v4066 = v4063 * v4060; // F4994
        if (!qcm_rare1a_e_finite(v4061)||!qcm_rare1a_e_finite(v4062)||!qcm_rare1a_e_finite(v4063)
            ||!qcm_rare1a_e_finite(v4064)||!qcm_rare1a_e_finite(v4065)||!qcm_rare1a_e_finite(v4066)) {r.issues=4u;return r;}
        mfp4068=float3(v4064, v4065, v4066); // F4998..5000 incoming4059.
    }
    uint v4072 = raw_r8.y & 4194304u; // F5002
    bool v4073 = v4072 == 0u; // F5003
    if (v4073) {r.issues=16u;return r;} // F5004 clear arm Burley4074 pending; all actual38 bit22 set.
    precise float v4120 = p.tx4008.x;precise float v4121 = p.tx4008.y;precise float v4122 = p.tx4008.z; // F5054..5056 incoming4067.
    precise float v4123 = v3999 + v2879; // F5057
    precise float v4124 = dot(float3(v4034, v4035, v4036),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F5058
    precise float v4125 = select(c.class828, v4123, v4034); // F5059
    precise float v4126 = select(c.class828, v4124, v4035); // F5060
    precise float v4127 = select(c.class828, 1.0, v4036); // F5061
    uint v4130 = scene24x & 16u; // F5064
    bool v4131 = v4130 == 0u; // F5065
    precise float3 cd4137 = float3(v4125, v4126, v4127);
    if (!v4131) {
        precise float v4133 = max(v4034,v4123); // F5069
        precise float v4134 = max(v4035,v4123); // F5070
        precise float v4135 = max(v4036,v4123); // F5071
        cd4137=float3(v4133, v4134, v4135); // F5075..5077 incoming4132.
    }
    precise float v4068 = mfp4068.x;precise float v4069 = mfp4068.y;precise float v4070 = mfp4068.z;
    precise float v4140 = dot(float3(v4068, v4069, v4070),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F5078
    precise float v4141 = select(c.class828, v4140, v4068); // F5079
    precise float v4142 = select(c.class828, v4140, v4069); // F5080
    precise float v4143 = select(c.class828, v4140, v4070); // F5081
    if (!qcm_rare1a_e_finite(v4123)||!qcm_rare1a_e_finite(v4124)||!qcm_rare1a_e_finite3(cd4137)
        ||!qcm_rare1a_e_finite(v4140)||!qcm_rare1a_e_finite(v4141)||!qcm_rare1a_e_finite(v4142)||!qcm_rare1a_e_finite(v4143)) {r.issues=4u;return r;}
    r.metal_excess4025=v4025;r.f04043=float3(v4043, v4044, v4045);r.g4046=v4046;
    r.cd4137=cd4137;r.mfp4141=float3(v4141, v4142, v4143);r.tx4120=float3(v4120, v4121, v4122);
    r.computed=1u;return r;
}
// Original dry predicate producer; inputs are actual primitive words, not a supplied rain/phi result.
qcm_Rare1aPDryPlan qcm_rare1a_p_dry_plan(uint frame_word4145, uint instance_word190, qcm_Rare1aPClass c, qcm_Rare1aEGate frame_gate, qcm_Rare1aEGate instance_gate) {
    qcm_Rare1aPDryPlan r = (qcm_Rare1aPDryPlan)0;r.frame_word4145=frame_word4145;r.instance_word190=instance_word190;
    r.issues=c.issues|qcm_rare1a_e_gate(frame_gate,1u)|qcm_rare1a_e_gate(instance_gate,1u);
    if (c.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    uint v4146 = frame_word4145 & 229376u; // F5084
    bool v4147 = v4146 == 0u; // F5085
    if (!v4147) {r.issues=16u;return r;} // classifier t65/t66 and actual sample_index request pending.
    uint v4184 = c.flags855; // F5132 incoming4136.
    precise float v4185 = 0.0; // F5133 incoming4136.
    uint v4188 = frame_word4145 & 237632u; // F5136
    bool v4189 = v4188 == 0u; // F5137
    if (!v4189) {r.issues=16u;return r;} // field t67/t70/t69/Legacy half path pending.
    precise float v4266 = v4185; // F5232 incoming4183.
    uint v4267 = 0u;uint v4268 = 64504u; // F5233..5234 incoming4183; original sentinel word preserved.
    uint v200 = instance_word190 & 65535u; // F536
    bool v858 = v200 == 65535u; // F1256, used F5254.
    if (!v858) {r.issues=16u;return r;} // table/global path incl mandatory Log4510 before empty-mask exit pending.
    r.instance200=v200;r.class4184=v4184;r.mask4185=v4185;r.field4266=v4266;
    r.field_words4267=uint2(v4267, v4268);r.computed=1u;return r;
}
// Original F5235..5241 executes even for the sentinel/dry arm.
qcm_Rare1aPDryGeometry qcm_rare1a_p_dry_geometry(float3 camera6xyz, float3 relative323, qcm_Rare1aEGate camera_gate, qcm_Rare1aEGate geometry_gate) {
    qcm_Rare1aPDryGeometry r = (qcm_Rare1aPDryGeometry)0;r.issues=qcm_rare1a_e_gate(camera_gate,1u)|qcm_rare1a_e_gate(geometry_gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(camera6xyz)||!qcm_rare1a_e_finite3(relative323)) {r.issues=4u;return r;}
    precise float v4270 = camera6xyz.x;precise float v4271 = camera6xyz.y;precise float v4272 = camera6xyz.z;
    precise float v323 = relative323.x;precise float v324 = relative323.y;precise float v325 = relative323.z;
    precise float v4273 = v4270 + v323; // F5239
    precise float v4274 = v4271 + v324; // F5240
    precise float v4275 = v4272 + v325; // F5241
    if (!qcm_rare1a_e_finite(v4273)||!qcm_rare1a_e_finite(v4274)||!qcm_rare1a_e_finite(v4275)) {r.issues=4u;return r;}
    r.position4273=float3(v4273, v4274, v4275);r.computed=1u;return r;
}
// Caller MUST execute the ten actual coarse calls F5242..5251 in their original order before this finish.
// All inputs below are private actual geometry derivative/producer carriers, not UI results.
qcm_Rare1aPDryFinal qcm_rare1a_p_dry_finish(qcm_Rare1aPResponse p, qcm_Rare1aPDryPlan plan, qcm_Rare1aPDryGeometry geom, float3 object_normal326, float3 object_position86, float3 dx4276, float3 dy4279, float2 uv_dy4282, float2 uv_dx4284, qcm_Rare1aEGate quad_gate, qcm_Rare1aEGate geometry_gate) {
    qcm_Rare1aPDryFinal r = (qcm_Rare1aPDryFinal)0;r.source=p.source;
    r.issues=p.issues|plan.issues|geom.issues|qcm_rare1a_e_gate(quad_gate,1u)|qcm_rare1a_e_gate(geometry_gate,1u);
    if (p.computed!=1u||plan.computed!=1u||geom.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if (plan.instance200!=65535u||plan.field4266!=0.0) {r.issues=16u;return r;}
    if (!qcm_rare1a_e_finite3(object_normal326)||!qcm_rare1a_e_finite3(object_position86)
        ||!qcm_rare1a_e_finite3(dx4276)||!qcm_rare1a_e_finite3(dy4279)
        ||!qcm_rare1a_e_finite2(uv_dy4282)||!qcm_rare1a_e_finite2(uv_dx4284)) {r.issues=4u;return r;}
    precise float v4286 = min(uv_dx4284.x,uv_dy4282.x); // F5252
    precise float v4287 = min(uv_dx4284.y,uv_dy4282.y); // F5253
    precise float v5385 = p.f04043.x;precise float v5386 = p.f04043.y;precise float v5387 = p.f04043.z; // F6523..6525 incoming4265.
    precise float v5388 = p.source.normal4011.x;precise float v5389 = p.source.normal4011.y;precise float v5390 = p.source.normal4011.z; // F6526..6528 incoming4265.
    precise float v5391 = p.cd4137.x;precise float v5392 = p.cd4137.y;precise float v5393 = p.cd4137.z; // F6529..6531 incoming4265.
    precise float v5394 = p.mfp4141.x;precise float v5395 = p.mfp4141.y;precise float v5396 = p.mfp4141.z; // F6532..6534 incoming4265.
    precise float v5397 = p.tx4120.x;precise float v5398 = p.tx4120.y;precise float v5399 = p.tx4120.z; // F6535..6537 incoming4265.
    precise float v5400 = p.g4046; // F6538 incoming4265.
    precise float v5401 = p.source.thickness4017;precise float v5402 = p.source.modifier4020;precise float v5403 = p.source.extra4021; // F6539..6541 incoming4265.
    precise float v5404 = p.source.other2844;precise float v5405 = p.source.other2845; // F6542..6543 incoming4265.
    precise float v5406 = object_normal326.x;precise float v5407 = object_normal326.y;precise float v5408 = object_normal326.z; // F6544..6546 incoming4265.
    precise float v5409 = object_position86.x;precise float v5410 = object_position86.y;precise float v5411 = object_position86.z; // F6547..6549 incoming4265.
    precise float v5412 = 0.0;precise float v5413 = 0.0;precise float v5414 = 0.0;precise float v5415 = 0.0; // F6550..6553 incoming4265.
    precise float v5416 = plan.field4266; // F6554 incoming4265.
    bool v5417 = v5416 != 0.0; // F6555
    if (v5417) {r.issues=16u;return r;} // actual rain5418 requires its own still pending mandatory producer.
    precise float v5965 = v5385;precise float v5966 = v5386;precise float v5967 = v5387; // F7178..7180 incoming5384.
    precise float v5968 = v5388;precise float v5969 = v5389;precise float v5970 = v5390; // F7181..7183 incoming5384.
    precise float v5971 = v5391;precise float v5972 = v5392;precise float v5973 = v5393; // F7184..7186 incoming5384.
    precise float v5974 = v5400; // F7187 incoming5384.
    precise float v5975 = v5401; // F7188 incoming5384.
    precise float v5976 = p.source.film4018; // F7189 incoming5384.
    precise float v5977 = p.source.amount4019; // F7190 incoming5384.
    precise float v5978 = v5402; // F7191 incoming5384.
    r.f05965=float3(v5965, v5966, v5967);r.normal5968=float3(v5968, v5969, v5970);
    r.cd5971=float3(v5971, v5972, v5973);r.g5974=v5974;r.thickness5975=v5975;r.film5976=v5976;r.amount5977=v5977;r.modifier5978=v5978;
    r.mfp5394=float3(v5394, v5395, v5396);r.tx5397=float3(v5397, v5398, v5399);
    r.extra5403=v5403;r.other5404=v5404;r.other5405=v5405;
    r.object_normal5406=float3(v5406, v5407, v5408);r.object_position5409=float3(v5409, v5410, v5411);
    r.quaternion5412=float4(v5412, v5413, v5414, v5415);r.weather5416=v5416;
    r.position4273=geom.position4273;r.object_dx4276=dx4276;r.object_dy4279=dy4279;r.uv_min4286=float2(v4286, v4287);
    r.classification4184=plan.class4184;r.computed=1u;return r;
}