// Complete value records and forward-used function declarations.
struct qcm_Rare1aEGate { uint provided; uint qualified; uint origin; };
struct qcm_Rare1aENv { float value; float3 negative_view; uint computed; uint issues; };
struct qcm_Rare1aEPlan { float2 t31_uv; float2 t32_uv; bool film_required; float3 f0; uint computed; uint issues; };
struct qcm_Rare1aEnergy { float3 rgb; float remainder; float reciprocal_gain; uint computed; uint issues; };
struct qcm_Rare1aViewFresnel { float value; float nv_word_float; uint computed; uint issues; };
struct qcm_Rare1aAmount { float3 mixed_reflection; float3 weighted_side; float factor; float retain; float energy; uint computed; uint issues; };
struct qcm_Rare1aCoverage { float value; uint computed; uint issues; };
struct qcm_Rare1aTransport { float3 tx_energy_coverage; float alpha_factor; float coverage; uint computed; uint issues; };
struct qcm_Rare1aAlpha { float value; uint computed; uint issues; };
struct qcm_Rare1aTargets { float4 target0; float3 target1; uint computed; uint issues; };
struct qcm_Rare1aMInstanceRaw {
    float value8; float value12; float value16; uint descriptor_index20;
    float4 colour32; float4 colour48; qcm_Rare1aEGate gate;
};
struct qcm_Rare1aMDescriptorRaw {
    uint row_index; float4 centre_radius0; uint2 packed16; qcm_Rare1aEGate gate;
};
struct qcm_Rare1aMSceneRaw { float3 scene196xyz; float4 scene8; float4 scene7; qcm_Rare1aEGate gate; };
struct qcm_Rare1aMUpstream {
    float3 relative323; float3 normal6668; float3 cd5971;
    float3 additive4002; float material5403; float material5978; float roughness_inverse6706;
    float3 reflection7267; float3 selected9856; float3 sidecolour2830;
    float amount_scale2839; float amount5977; float3 f0_selected; float3 cd5394;
    float3 diffuse7271; uint computed; uint issues; qcm_Rare1aEGate gate;
};
struct qcm_Rare1aMInstance {
    float influence9943; float influence9944; float3 colour9965;
    float instance12; float4 colour48; uint computed; uint issues;
};
struct qcm_Rare1aMResponse {
    float3 emission10011; float coefficient10047; float extra10056;
    float3 colour10076; float3 additive10080; uint computed; uint issues;
};
struct qcm_Rare1aMBasis { float3 rgb10122; uint computed; uint issues; };
struct qcm_Rare1aMDistribution {
    float3 reflection10228; float3 diffuse10231; qcm_Rare1aTransport transport;
    float reciprocal_gain10238; uint computed; uint issues;
};
struct qcm_Rare1aRNormal { float3 value; float scale6671; uint computed; uint issues; };
struct qcm_Rare1aRSmoothness { float value6015; uint computed; uint issues; };
struct qcm_Rare1aRX { float3 abs_x; uint computed; uint issues; };
struct qcm_Rare1aRoughness { float inverse6706; float value6707; uint computed; uint issues; };
qcm_Rare1aEGate qcm_Rare1aEGate_make(uint provided, uint qualified, uint origin);
qcm_Rare1aENv qcm_Rare1aENv_make(float value, float3 negative_view, uint computed, uint issues);
bool qcm_rare1a_e_finite(float x);
bool qcm_rare1a_e_finite2(float2 x);
bool qcm_rare1a_e_finite3(float3 x);
uint qcm_rare1a_e_gate(qcm_Rare1aEGate g, uint expected_origin);
qcm_Rare1aENv qcm_rare1a_e_nv(float3 relative323, float3 normal5968, qcm_Rare1aEGate geometry_gate);
qcm_Rare1aEPlan qcm_rare1a_e_plan(qcm_Rare1aENv nv, float roughness6707, float film5976, float3 f0_selected, qcm_Rare1aEGate material_gate, uint raw_r8z, qcm_Rare1aEGate raw_gate);
qcm_Rare1aEnergy qcm_rare1a_e_sample(qcm_Rare1aEPlan plan, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_Rare1aEGate t31_gate, qcm_Rare1aEGate t32_gate, qcm_Rare1aEGate sampler_gate);
qcm_Rare1aViewFresnel qcm_rare1a_e_view_fresnel(qcm_Rare1aENv nv, float dx9968, float dy9969, float instance12, float2 scene7yz, qcm_Rare1aEGate quad_gate, qcm_Rare1aEGate instance_gate);
qcm_Rare1aAmount qcm_rare1a_e_amount(qcm_Rare1aViewFresnel view, qcm_Rare1aEnergy energy, float3 reflection7267, float3 selected9856, float3 sidecolour2830, float amount_scale2839, float amount5977, qcm_Rare1aEGate producer_gate);
qcm_Rare1aCoverage qcm_rare1a_e_coverage(float layer_weight2834, uint4 packed225_228, uint control211, qcm_Rare1aEGate layer_gate, qcm_Rare1aEGate instance_gate);
qcm_Rare1aTransport qcm_rare1a_e_transport(qcm_Rare1aBeer view_beer, qcm_Rare1aAmount amount, qcm_Rare1aCoverage coverage4015, float roughness_inverse6706, float f0_green5966, float3 cd5394, qcm_Rare1aEGate producer_gate, uint raw_r8y, qcm_Rare1aEGate raw_gate);
qcm_Rare1aAlpha qcm_rare1a_e_alpha(qcm_Rare1aTransport t);
qcm_Rare1aTargets qcm_rare1a_e_targets(float3 rgb_before_multiplier, float3 rgb_after_multiplier, float alpha18351, uint raw_r8z, qcm_Rare1aEGate terminal_gate);
qcm_Rare1aMInstanceRaw qcm_Rare1aMInstanceRaw_make(float value8, float value12, float value16, uint descriptor_index20, float4 colour32, float4 colour48, qcm_Rare1aEGate gate);
qcm_Rare1aMDescriptorRaw qcm_Rare1aMDescriptorRaw_make(uint row_index, float4 centre_radius0, uint2 packed16, qcm_Rare1aEGate gate);
qcm_Rare1aMSceneRaw qcm_Rare1aMSceneRaw_make(float3 scene196xyz, float4 scene8, float4 scene7, qcm_Rare1aEGate gate);
qcm_Rare1aMInstance qcm_rare1a_m_instance(qcm_Rare1aMInstanceRaw i, qcm_Rare1aMDescriptorRaw d, qcm_Rare1aMSceneRaw s, qcm_Rare1aMUpstream u);
qcm_Rare1aMResponse qcm_rare1a_m_response(qcm_Rare1aMInstance i, qcm_Rare1aMSceneRaw s, qcm_Rare1aMUpstream u, qcm_Rare1aENv nv, qcm_Rare1aViewFresnel view);
qcm_Rare1aMBasis qcm_rare1a_m_basis(qcm_Rare1aMResponse response, qcm_Rare1aAmount amount, qcm_Rare1aMUpstream u);
qcm_Rare1aMDistribution qcm_rare1a_m_distribution(qcm_Rare1aMBasis basis, qcm_Rare1aMResponse response, qcm_Rare1aAmount amount, qcm_Rare1aEnergy energy, qcm_Rare1aMUpstream u, qcm_Rare1aENv nv, qcm_Rare1aBeer tx5397, qcm_Rare1aCoverage coverage4015, uint4 raw_r8, qcm_Rare1aEGate raw_gate);
qcm_Rare1aMDistribution qcm_rare1a_m_evaluate(qcm_Rare1aMInstanceRaw i, qcm_Rare1aMDescriptorRaw d, qcm_Rare1aMSceneRaw s, qcm_Rare1aMUpstream u, qcm_Rare1aENv nv, float dx9968, float dy9969, qcm_Rare1aEGate quad_gate, qcm_Rare1aEnergy energy, qcm_Rare1aBeer tx5397, qcm_Rare1aCoverage coverage4015, uint4 raw_r8, qcm_Rare1aEGate raw_gate);
qcm_Rare1aRSmoothness qcm_rare1a_r_smoothness(float g5974, qcm_Rare1aEGate material_gate);
qcm_Rare1aRNormal qcm_rare1a_r_normal(float3 raw116, bool front_facing, float camera9z, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate camera_gate);
qcm_Rare1aRX qcm_rare1a_r_x(float3 dx6672, qcm_Rare1aEGate quad_gate);
qcm_Rare1aRoughness qcm_rare1a_r_finish(qcm_Rare1aRNormal base, qcm_Rare1aRX x, float3 dy6678, qcm_Rare1aRSmoothness smoothness, qcm_Rare1aEGate quad_gate);
// requires: qcm_rare1a_side_beer
// Private bounded Own PS1a6636 source consumer candidate.
// Reference finite domains only: not original fast/native equivalence, not a full material caller.
// RG t31 and optional RGB t32 are sampled here in their original order; no completed energy UI input.

qcm_Rare1aEGate qcm_Rare1aEGate_make(uint provided, uint qualified, uint origin) { qcm_Rare1aEGate result_struct = {provided, qualified, origin}; return result_struct; }

qcm_Rare1aENv qcm_Rare1aENv_make(float value, float3 negative_view, uint computed, uint issues) { qcm_Rare1aENv result_struct = {value, negative_view, computed, issues}; return result_struct; }








bool qcm_rare1a_e_finite(float x) {return (asuint(x)&0x7fffffffu)<0x7f800000u;}
bool qcm_rare1a_e_finite2(float2 x) {return qcm_rare1a_e_finite(x.x)&&qcm_rare1a_e_finite(x.y);}
bool qcm_rare1a_e_finite3(float3 x) {return qcm_rare1a_e_finite(x.x)&&qcm_rare1a_e_finite(x.y)&&qcm_rare1a_e_finite(x.z);}
// Candidate API failures, not original DXIL/GPU issues. Origin is independently supplied by the caller.
uint qcm_rare1a_e_gate(qcm_Rare1aEGate g, uint expected_origin) {
    if (g.provided==0u) {return 1u;}
    if (g.provided!=1u||g.qualified!=1u) {return 2u;}
    if (g.origin!=expected_origin||(expected_origin!=1u&&expected_origin!=2u)) {return 32u;}
    return 0u;
}
// Own F1296..1303 then F8019..8020: relative eye ray and own final material normal, not generic view_dir.
qcm_Rare1aENv qcm_rare1a_e_nv(float3 relative323, float3 normal5968, qcm_Rare1aEGate geometry_gate) {
    qcm_Rare1aENv r = (qcm_Rare1aENv)0;r.issues=qcm_rare1a_e_gate(geometry_gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(relative323)||!qcm_rare1a_e_finite3(normal5968)) {r.issues=4u;return r;}
    precise float v323 = relative323.x;precise float v324 = relative323.y;precise float v325 = relative323.z;
    precise float v5968 = normal5968.x;precise float v5969 = normal5968.y;precise float v5970 = normal5968.z;
    precise float v892 = dot(float3(v323, v324, v325),float3(v323, v324, v325)); // F1296
    if (!qcm_rare1a_e_finite(v892)) {r.issues=4u;return r;}
    if (v892<=0.0) {r.issues=8u;return r;}
    precise float v893 = rsqrt(v892); // F1297
    precise float v894 = v893 * v323; // F1298
    precise float v895 = -0.0 - v894; // F1299
    precise float v896 = v893 * v324; // F1300
    precise float v897 = -0.0 - v896; // F1301
    precise float v898 = v893 * v325; // F1302
    precise float v899 = -0.0 - v898; // F1303
    if (!qcm_rare1a_e_finite(v893)||!qcm_rare1a_e_finite(v894)||!qcm_rare1a_e_finite(v895)||!qcm_rare1a_e_finite(v896)||!qcm_rare1a_e_finite(v897)||!qcm_rare1a_e_finite(v898)||!qcm_rare1a_e_finite(v899)) {r.issues=4u;return r;}
    precise float v6753 = dot(float3(v5968, v5969, v5970),float3(v895, v897, v899)); // F8019
    if (!qcm_rare1a_e_finite(v6753)) {r.issues=4u;return r;}
    precise float v6754 = clamp(v6753,0.0,1.0); // F8020
    r.value=v6754;r.negative_view=float3(v895, v897, v899);r.computed=1u;return r;
}
// F8562..8565. f0 B already has the original class6751 select; caller must produce that class phi.
qcm_Rare1aEPlan qcm_rare1a_e_plan(qcm_Rare1aENv nv, float roughness6707, float film5976, float3 f0_selected, qcm_Rare1aEGate material_gate, uint raw_r8z, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aEPlan r = (qcm_Rare1aEPlan)0;r.issues=nv.issues|qcm_rare1a_e_gate(material_gate,1u)|qcm_rare1a_e_gate(raw_gate,2u);
    if (nv.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if ((raw_r8z&1048576u)!=0u) {r.issues=16u;return r;}
    if (!qcm_rare1a_e_finite(nv.value)||!qcm_rare1a_e_finite(roughness6707)
        ||!qcm_rare1a_e_finite(film5976)||!qcm_rare1a_e_finite3(f0_selected)) {r.issues=4u;return r;}
    precise float v6754 = nv.value;precise float v6707 = roughness6707;
    precise float v7286 = v6754 * 0.984375; // F8562
    precise float v7287 = v6707 * 0.984375; // F8563
    precise float v7288 = v7286 + 0.0078125; // F8564
    precise float v7289 = v7287 + 0.0078125; // F8565
    if (!qcm_rare1a_e_finite(v7286)||!qcm_rare1a_e_finite(v7287)||!qcm_rare1a_e_finite(v7288)||!qcm_rare1a_e_finite(v7289)) {r.issues=4u;return r;}
    r.t31_uv=float2(v7288, v7289);r.t32_uv=float2(film5976, v6754);
    r.film_required=film5976>0.0;r.f0=f0_selected;r.computed=1u;return r;
}
// Own F8566 t31 RG; F8580 optional t32 RGB. One s3 is the original SamplerState relation.
// The s3 state itself must be explicitly authored/qualified; asset origin2 does not qualify the SamplerState.
qcm_Rare1aEnergy qcm_rare1a_e_sample(qcm_Rare1aEPlan plan, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_Rare1aEGate t31_gate, qcm_Rare1aEGate t32_gate, qcm_Rare1aEGate sampler_gate) {
    qcm_Rare1aEnergy r = (qcm_Rare1aEnergy)0;r.issues=plan.issues|qcm_rare1a_e_gate(t31_gate,2u)|qcm_rare1a_e_gate(sampler_gate,1u);
    if (plan.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float4 lut31 = t31.SampleLevel(s3, plan.t31_uv, 0.0); // F8566: once; only RG is consumed.
    if (!qcm_rare1a_e_finite2(lut31.rg)) {r.issues=4u;return r;}
    precise float v7291 = lut31.r;precise float v7292 = lut31.g;
    precise float v5965 = plan.f0.r;precise float v5966 = plan.f0.g;precise float v6752 = plan.f0.b;
    precise float v7293 = v7291 * v5965; // F8569
    precise float v7294 = v7291 * v5966; // F8570
    precise float v7295 = v7291 * v6752; // F8571
    precise float v7296 = v7293 + v7292; // F8572
    precise float v7297 = v7294 + v7292; // F8573
    precise float v7298 = v7295 + v7292; // F8574
    precise float v7299 = v7291 + v7292; // F8575
    if (!qcm_rare1a_e_finite(v7293)||!qcm_rare1a_e_finite(v7294)||!qcm_rare1a_e_finite(v7295)||!qcm_rare1a_e_finite(v7296)||!qcm_rare1a_e_finite(v7297)||!qcm_rare1a_e_finite(v7298)||!qcm_rare1a_e_finite(v7299)) {r.issues=4u;return r;}
    r.rgb=float3(v7296, v7297, v7298);
    if (plan.film_required) {
        r.issues=qcm_rare1a_e_gate(t32_gate,2u);if (r.issues!=0u) {return r;}
        precise float3 lut32 = t32.SampleLevel(s3, plan.t32_uv, 0.0).rgb; // F8580: original conditional second sample.
        if (!qcm_rare1a_e_finite3(lut32)) {r.issues=4u;return r;}
        precise float v7303 = lut32.r;precise float v7304 = lut32.g;precise float v7305 = lut32.b;
        precise float v7306 = v7303 + -0.5; // F8584
        precise float v7307 = v7304 + -0.5; // F8585
        precise float v7308 = v7305 + -0.5; // F8586
        precise float v7309 = 1.0 - v5965; // F8587
        precise float v7310 = 1.0 - v5966; // F8588
        precise float v7311 = 1.0 - v6752; // F8589
        precise float v7312 = v5965 * 4.0; // F8590
        precise float v7313 = v7312 * v7309; // F8591
        precise float v7314 = v7313 * v7306; // F8592
        precise float v7315 = v5966 * 4.0; // F8593
        precise float v7316 = v7315 * v7310; // F8594
        precise float v7317 = v7316 * v7307; // F8595
        precise float v7318 = v6752 * 4.0; // F8596
        precise float v7319 = v7318 * v7311; // F8597
        precise float v7320 = v7319 * v7308; // F8598
        precise float v7321 = v7314 + v7296; // F8599
        precise float v7322 = v7317 + v7297; // F8600
        precise float v7323 = v7320 + v7298; // F8601
        if (!qcm_rare1a_e_finite(v7306)||!qcm_rare1a_e_finite(v7307)||!qcm_rare1a_e_finite(v7308)||!qcm_rare1a_e_finite(v7309)||!qcm_rare1a_e_finite(v7310)||!qcm_rare1a_e_finite(v7311)||!qcm_rare1a_e_finite(v7312)||!qcm_rare1a_e_finite(v7313)||!qcm_rare1a_e_finite(v7314)||!qcm_rare1a_e_finite(v7315)||!qcm_rare1a_e_finite(v7316)||!qcm_rare1a_e_finite(v7317)||!qcm_rare1a_e_finite(v7318)||!qcm_rare1a_e_finite(v7319)||!qcm_rare1a_e_finite(v7320)||!qcm_rare1a_e_finite(v7321)||!qcm_rare1a_e_finite(v7322)||!qcm_rare1a_e_finite(v7323)) {r.issues=4u;return r;}
        precise float v7324 = clamp(v7321,0.0,1.0); // F8602
        precise float v7325 = clamp(v7322,0.0,1.0); // F8603
        precise float v7326 = clamp(v7323,0.0,1.0); // F8604
        r.rgb=float3(v7324, v7325, v7326);
    }
    precise float v7328 = r.rgb.r;precise float v7329 = r.rgb.g;precise float v7330 = r.rgb.b;
    if (v7299==0.0) {r.issues=8u;return r;}
    precise float v7331 = 1.0 / v7299; // F8611
    precise float v7332 = v7331 + -1.0; // F8612
    precise float v7333 = max(v7329,v7330); // F8613
    precise float v7334 = max(v7328,v7333); // F8614
    precise float v7335 = 1.0 - v7334; // F8615
    if (!qcm_rare1a_e_finite(v7331)||!qcm_rare1a_e_finite(v7332)||!qcm_rare1a_e_finite(v7333)||!qcm_rare1a_e_finite(v7334)||!qcm_rare1a_e_finite(v7335)) {r.issues=4u;return r;}
    r.reciprocal_gain=v7332;r.remainder=v7335;r.computed=1u;return r;
}
// Own F11550..11575. dx/dy MUST come from actual uniformly executed NV coarse derivatives.
// Do not differentiate a failed zero carrier after a varying return and claim a qualified NV quad.
qcm_Rare1aViewFresnel qcm_rare1a_e_view_fresnel(qcm_Rare1aENv nv, float dx9968, float dy9969, float instance12, float2 scene7yz, qcm_Rare1aEGate quad_gate, qcm_Rare1aEGate instance_gate) {
    qcm_Rare1aViewFresnel r = (qcm_Rare1aViewFresnel)0;r.issues=nv.issues|qcm_rare1a_e_gate(quad_gate,1u)|qcm_rare1a_e_gate(instance_gate,1u);
    if (nv.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(dx9968)||!qcm_rare1a_e_finite(dy9969)||!qcm_rare1a_e_finite(instance12)
        ||!qcm_rare1a_e_finite2(scene7yz)) {r.issues=4u;return r;}
    precise float v6754 = nv.value;precise float v9968 = dx9968;precise float v9969 = dy9969;precise float v9862 = instance12;
    precise float v9977 = scene7yz.y;precise float v9978 = scene7yz.x;
    precise float v9970 = v9968 * v9968; // F11552
    precise float v9971 = v9969 * v9969; // F11553
    precise float v9972 = v9971 + v9970; // F11554
    if (!qcm_rare1a_e_finite(v9970)||!qcm_rare1a_e_finite(v9971)||!qcm_rare1a_e_finite(v9972)) {r.issues=4u;return r;}
    precise float v9973 = sqrt(v9972); // F11555
    precise float v9974 = max(v9973,v9862); // F11556
    precise float v9975 = clamp(v9974,0.0,1.0); // F11557
    precise float v9979 = v9977 - v9978; // F11561
    precise float v9980 = v9979 * v9975; // F11562
    precise float v9981 = v9980 + v9978; // F11563
    precise float v9982 = v9981 * 4.0; // F11564
    precise float v9983 = 5.0 - v9982; // F11565
    precise float v9984 = 1.0 - v6754; // F11566
    precise float v9985 = v9981 * 4261169664.0; // F11567
    precise float v9986 = v9985 + -4261169664.0; // F11568
    int v9987 = asint(v9984); // F11569
    precise float v9988 = float(v9987); // F11570
    precise float v9989 = v9983 * v9988; // F11571
    precise float v9990 = v9986 + v9989; // F11572
    if (!qcm_rare1a_e_finite(v9979)||!qcm_rare1a_e_finite(v9980)||!qcm_rare1a_e_finite(v9981)||!qcm_rare1a_e_finite(v9982)||!qcm_rare1a_e_finite(v9983)||!qcm_rare1a_e_finite(v9984)||!qcm_rare1a_e_finite(v9985)||!qcm_rare1a_e_finite(v9986)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v9988)||!qcm_rare1a_e_finite(v9989)||!qcm_rare1a_e_finite(v9990)) {r.issues=4u;return r;}
    // This finite source cut never assigns semantics to original undefined F2I operands.
    if (v9990 < -2147483648.0||v9990 >= 2147483648.0) {r.issues=8u;return r;}
    int v9991 = int(v9990); // F11573
    precise float v9992 = asfloat(v9991); // F11574
    if (!qcm_rare1a_e_finite(v9992)) {r.issues=4u;return r;}
    precise float v9993 = clamp(v9992,0.0,1.0); // F11575
    r.value=v9993;r.nv_word_float=v9988;r.computed=1u;return r;
}
// Own F11669..11695. These intermediate reflection/side carriers are producer outputs, NEVER UI RGB.
qcm_Rare1aAmount qcm_rare1a_e_amount(qcm_Rare1aViewFresnel view, qcm_Rare1aEnergy energy, float3 reflection7267, float3 selected9856, float3 sidecolour2830, float amount_scale2839, float amount5977, qcm_Rare1aEGate producer_gate) {
    qcm_Rare1aAmount r = (qcm_Rare1aAmount)0;r.issues=view.issues|energy.issues|qcm_rare1a_e_gate(producer_gate,1u);
    if (view.computed!=1u||energy.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(reflection7267)||!qcm_rare1a_e_finite3(selected9856)||!qcm_rare1a_e_finite3(sidecolour2830)
        ||!qcm_rare1a_e_finite(amount_scale2839)||!qcm_rare1a_e_finite(amount5977)) {r.issues=4u;return r;}
    precise float v7267 = reflection7267.r;precise float v7268 = reflection7267.g;precise float v7269 = reflection7267.b;
    precise float v9856 = selected9856.r;precise float v9857 = selected9856.g;precise float v9858 = selected9856.b;
    precise float v2830 = sidecolour2830.r;precise float v2831 = sidecolour2830.g;precise float v2832 = sidecolour2830.b;
    precise float v2839 = amount_scale2839;precise float v5977 = amount5977;precise float v9988 = view.nv_word_float;precise float v7335 = energy.remainder;
    precise float v10083 = v7267 - v9856; // F11669
    precise float v10084 = v7268 - v9857; // F11670
    precise float v10085 = v7269 - v9858; // F11671
    precise float v10086 = v10083 * v2839; // F11672
    precise float v10087 = v10084 * v2839; // F11673
    precise float v10088 = v10085 * v2839; // F11674
    precise float v10089 = v10086 + v9856; // F11675
    precise float v10090 = v10087 + v9857; // F11676
    precise float v10091 = v10088 + v9858; // F11677
    precise float v10092 = v2839 * 4.0; // F11678
    precise float v10093 = 5.0 - v10092; // F11679
    precise float v10094 = v2839 * 4261169664.0; // F11680
    precise float v10095 = v10094 + -4261169664.0; // F11681
    precise float v10096 = v9988 * v10093; // F11682
    precise float v10097 = v10095 + v10096; // F11683
    if (!qcm_rare1a_e_finite(v10083)||!qcm_rare1a_e_finite(v10084)||!qcm_rare1a_e_finite(v10085)||!qcm_rare1a_e_finite(v10086)||!qcm_rare1a_e_finite(v10087)||!qcm_rare1a_e_finite(v10088)||!qcm_rare1a_e_finite(v10089)||!qcm_rare1a_e_finite(v10090)||!qcm_rare1a_e_finite(v10091)||!qcm_rare1a_e_finite(v10092)||!qcm_rare1a_e_finite(v10093)||!qcm_rare1a_e_finite(v10094)||!qcm_rare1a_e_finite(v10095)||!qcm_rare1a_e_finite(v10096)||!qcm_rare1a_e_finite(v10097)) {r.issues=4u;return r;}
    if (v10097 < -2147483648.0||v10097 >= 2147483648.0) {r.issues=8u;return r;}
    int v10098 = int(v10097); // F11684
    precise float v10099 = asfloat(v10098); // F11685
    if (!qcm_rare1a_e_finite(v10099)) {r.issues=4u;return r;}
    precise float v10100 = clamp(v10099,0.0,1.0); // F11686
    precise float v10101 = v10100 * v5977; // F11687
    precise float v10102 = v10089 * v2830; // F11688
    precise float v10103 = v10102 * v10101; // F11689
    precise float v10104 = v10090 * v2831; // F11690
    precise float v10105 = v10104 * v10101; // F11691
    precise float v10106 = v10091 * v2832; // F11692
    precise float v10107 = v10106 * v10101; // F11693
    precise float v10108 = 1.0 - v10101; // F11694
    precise float v10109 = v10108 * v7335; // F11695
    if (!qcm_rare1a_e_finite(v10100)||!qcm_rare1a_e_finite(v10101)||!qcm_rare1a_e_finite(v10102)||!qcm_rare1a_e_finite(v10103)||!qcm_rare1a_e_finite(v10104)||!qcm_rare1a_e_finite(v10105)||!qcm_rare1a_e_finite(v10106)||!qcm_rare1a_e_finite(v10107)||!qcm_rare1a_e_finite(v10108)||!qcm_rare1a_e_finite(v10109)) {r.issues=4u;return r;}
    r.mixed_reflection=float3(v10089, v10090, v10091);r.weighted_side=float3(v10103, v10105, v10107);
    r.factor=v10101;r.retain=v10108;r.energy=v10109;r.computed=1u;return r;
}
// Original t24 selected-instance primitive words, not editable completed coverage. F573..591 executes even in direct branch.
qcm_Rare1aCoverage qcm_rare1a_e_coverage(float layer_weight2834, uint4 packed225_228, uint control211, qcm_Rare1aEGate layer_gate, qcm_Rare1aEGate instance_gate) {
    qcm_Rare1aCoverage r = (qcm_Rare1aCoverage)0;r.issues=qcm_rare1a_e_gate(layer_gate,1u)|qcm_rare1a_e_gate(instance_gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(layer_weight2834)) {r.issues=4u;return r;}
    uint v233 = control211&255u;precise float v234 = float(v233);uint v235 = uint(v234);
    bool direct239 = (v235&1u)==0u;
    uint v240 = control211>>8u;uint v241 = v240&255u;precise float v242 = float(v241);uint v243 = uint(v242);precise float v244 = float(v243);
    precise float v245 = v244*0.003921568859368563; // F585: exact LLVM textual constant.
    uint v246 = control211>>16u;uint v247 = v246&255u;precise float v248 = float(v247);uint v249 = uint(v248);precise float v250 = float(v249);
    if (v250==0.0) {r.issues=8u;return r;} // Mandatory original F591 division; even direct branch has this obligation.
    precise float v251 = 254.99998474121094/v250;
    uint v3034 = packed225_228.x;uint v3035 = packed225_228.y;
    uint v3036 = v3034&65535u;precise float v3037 = float2(f16tof32((v3036) & 65535u), f16tof32((v3036) >> 16u)).x;
    uint v3038 = v3034>>16u;precise float v3039 = float2(f16tof32((v3038) & 65535u), f16tof32((v3038) >> 16u)).x;
    uint v3040 = v3035&65535u;precise float v3041 = float2(f16tof32((v3040) & 65535u), f16tof32((v3040) >> 16u)).x;
    uint v3042 = v3035>>16u;precise float v3043 = float2(f16tof32((v3042) & 65535u), f16tof32((v3042) >> 16u)).x;
    uint v3044 = packed225_228.z;uint v3045 = v3044<<4u;uint v3046 = v3045&32752u;precise float v3047 = float2(f16tof32((v3046) & 65535u), f16tof32((v3046) >> 16u)).x;
    uint v3048 = v3044>>7u;uint v3049 = v3048&32752u;precise float v3050 = float2(f16tof32((v3049) & 65535u), f16tof32((v3049) >> 16u)).x;
    uint v3051 = v3044>>22u;uint v3052 = v3051<<5u;precise float v3053 = float2(f16tof32((v3052) & 65535u), f16tof32((v3052) >> 16u)).x;
    uint v3054 = packed225_228.w;uint v3055 = v3054&65535u;precise float v3056 = float2(f16tof32((v3055) & 65535u), f16tof32((v3055) >> 16u)).x;
    // All original conversions above really execute before the branch. No absent selected row becomes neutral.
    if (!qcm_rare1a_e_finite(v251)||!qcm_rare1a_e_finite3(float3(v3037, v3039, v3041))
        ||!qcm_rare1a_e_finite(v3043)||!qcm_rare1a_e_finite3(float3(v3047, v3050, v3053))
        ||!qcm_rare1a_e_finite(v3056)) {r.issues=4u;return r;}
    precise float v2834 = layer_weight2834;
    if (direct239) {
        precise float v3081 = v3043 * v2834; // F3893
        if (!qcm_rare1a_e_finite(v3081)) {r.issues=4u;return r;}
        r.value=v3081;
    } else {
        precise float v3061 = v245 + 1.0; // F3871
        precise float v3062 = v3043 * v3061; // F3872
        precise float v3063 = v3062 - v245; // F3873
        precise float v3064 = clamp(v3063,0.0,1.0); // F3874
        precise float v3065 = v2834 * v251; // F3875
        precise float v3066 = clamp(v3065,0.0,1.0); // F3876
        precise float v3067 = v3061 - v3064; // F3877
        precise float v3068 = clamp(v3067,0.0,1.0); // F3878
        precise float v3069 = 1.0 - v245; // F3879
        precise float v3070 = v3069 - v3064; // F3880
        precise float v3071 = clamp(v3070,0.0,1.0); // F3881
        precise float v3072 = v3068 - v3071; // F3882
        precise float v3073 = v3066 - v3071; // F3883
        if (!qcm_rare1a_e_finite(v3061)||!qcm_rare1a_e_finite(v3062)||!qcm_rare1a_e_finite(v3063)||!qcm_rare1a_e_finite(v3064)||!qcm_rare1a_e_finite(v3065)||!qcm_rare1a_e_finite(v3066)||!qcm_rare1a_e_finite(v3067)||!qcm_rare1a_e_finite(v3068)||!qcm_rare1a_e_finite(v3069)||!qcm_rare1a_e_finite(v3070)||!qcm_rare1a_e_finite(v3071)||!qcm_rare1a_e_finite(v3072)||!qcm_rare1a_e_finite(v3073)) {r.issues=4u;return r;}
        if (v3072==0.0) {r.issues=8u;return r;}
        precise float v3074 = v3073 / v3072; // F3884
        if (!qcm_rare1a_e_finite(v3074)) {r.issues=4u;return r;}
        precise float v3075 = clamp(v3074,0.0,1.0); // F3885
        precise float v3076 = v3075 * 2.0; // F3886
        precise float v3077 = 3.0 - v3076; // F3887
        precise float v3078 = v3075 * v3075; // F3888
        precise float v3079 = v3078 * v3077; // F3889
        if (!qcm_rare1a_e_finite(v3075)||!qcm_rare1a_e_finite(v3076)||!qcm_rare1a_e_finite(v3077)||!qcm_rare1a_e_finite(v3078)||!qcm_rare1a_e_finite(v3079)) {r.issues=4u;return r;}
        r.value=v3079;
    }
    r.computed=1u;return r;
}
// F11718..11759: genuine positive-finite angular Beer leaf from immutable Side/Beer parent.
// Coverage input must be the selected own post-wet phi4015, not merely the pre-wet3083 above.
qcm_Rare1aTransport qcm_rare1a_e_transport(qcm_Rare1aBeer view_beer, qcm_Rare1aAmount amount, qcm_Rare1aCoverage coverage4015, float roughness_inverse6706, float f0_green5966, float3 cd5394, qcm_Rare1aEGate producer_gate, uint raw_r8y, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aTransport r = (qcm_Rare1aTransport)0;r.issues=view_beer.issues|amount.issues|coverage4015.issues
        |qcm_rare1a_e_gate(producer_gate,1u)|qcm_rare1a_e_gate(raw_gate,2u);
    if (view_beer.computed!=1u||amount.computed!=1u||coverage4015.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    if ((raw_r8y&4194304u)==0u) {r.issues=16u;return r;} // This actual38 finite Beer domain; no other-family Burley.
    if (!qcm_rare1a_e_finite3(view_beer.value)||!qcm_rare1a_e_finite(amount.energy)||!qcm_rare1a_e_finite(coverage4015.value)
        ||!qcm_rare1a_e_finite(roughness_inverse6706)||!qcm_rare1a_e_finite(f0_green5966)
        ||!qcm_rare1a_e_finite3(cd5394)) {r.issues=4u;return r;}
    precise float v10145 = view_beer.value.r;precise float v10146 = view_beer.value.g;precise float v10147 = view_beer.value.b;
    precise float v10109 = amount.energy;precise float v4015 = coverage4015.value;
    precise float v10148 = v10145 * v10109; // F11738
    precise float v10149 = v10146 * v10109; // F11739
    precise float v10150 = v10147 * v10109; // F11740
    precise float v10151 = v10148 + -1.0; // F11741
    precise float v10152 = v10149 + -1.0; // F11742
    precise float v10153 = v10150 + -1.0; // F11743
    precise float v10154 = v10151 * v4015; // F11744
    precise float v10155 = v10152 * v4015; // F11745
    precise float v10156 = v10153 * v4015; // F11746
    precise float v10157 = v10154 + 1.0; // F11747
    precise float v10158 = v10155 + 1.0; // F11748
    precise float v10159 = v10156 + 1.0; // F11749
    if (!qcm_rare1a_e_finite(v10148)||!qcm_rare1a_e_finite(v10149)||!qcm_rare1a_e_finite(v10150)||!qcm_rare1a_e_finite(v10151)||!qcm_rare1a_e_finite(v10152)||!qcm_rare1a_e_finite(v10153)||!qcm_rare1a_e_finite(v10154)||!qcm_rare1a_e_finite(v10155)||!qcm_rare1a_e_finite(v10156)||!qcm_rare1a_e_finite(v10157)||!qcm_rare1a_e_finite(v10158)||!qcm_rare1a_e_finite(v10159)) {r.issues=4u;return r;}
    r.tx_energy_coverage=float3(v10157, v10158, v10159);
    // The bit22-set branch ALSO enters original F11779..11796. It does not select the 10205=1 phi arm.
    precise float v6706 = roughness_inverse6706;precise float v5966 = f0_green5966;
    precise float v5394 = cd5394.r;precise float v5395 = cd5394.g;precise float v5396 = cd5394.b;
    precise float v10188 = v6706 * v4015; // F11780
    precise float v10189 = 1.0 - v10188; // F11781
    precise float v10190 = clamp(v10189,0.0,1.0); // F11782
    precise float v10191 = 1.0 - v10190; // F11783
    precise float v10192 = v5966 * 4.7037506103515625; // F11784
    precise float v10193 = v10192 + 0.427946001291275; // F11785
    precise float v10194 = v10191 * v10193; // F11786
    precise float v10195 = dot(float3(v5394, v5395, v5396),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F11787
    precise float v10196 = v10194 + v10195; // F11788
    precise float v10197 = clamp(v10196,0.0,1.0); // F11789
    precise float v10198 = max(v10197,0.029999999329447746); // F11790
    precise float v10199 = v10198 * v10198; // F11791
    precise float v10200 = v10199 * v10199; // F11792
    precise float v10201 = v10200 * -3.321929931640625; // F11793
    precise float v10202 = exp2(v10201); // F11794
    precise float v10203 = 1.0 - v10202; // F11795
    if (!qcm_rare1a_e_finite(v10188)||!qcm_rare1a_e_finite(v10189)||!qcm_rare1a_e_finite(v10190)||!qcm_rare1a_e_finite(v10191)||!qcm_rare1a_e_finite(v10192)||!qcm_rare1a_e_finite(v10193)||!qcm_rare1a_e_finite(v10194)||!qcm_rare1a_e_finite(v10195)||!qcm_rare1a_e_finite(v10196)||!qcm_rare1a_e_finite(v10197)||!qcm_rare1a_e_finite(v10198)||!qcm_rare1a_e_finite(v10199)||!qcm_rare1a_e_finite(v10200)||!qcm_rare1a_e_finite(v10201)||!qcm_rare1a_e_finite(v10202)||!qcm_rare1a_e_finite(v10203)) {r.issues=4u;return r;}
    precise float v10205 = v10203;precise float v10213 = 1.0-v10205;r.alpha_factor=v10213;
    r.coverage=v4015;r.computed=1u;return r;
}
// F18267..18278: original second coverage application. Preserve even when Beer alpha_factor=0.
qcm_Rare1aAlpha qcm_rare1a_e_alpha(qcm_Rare1aTransport t) {
    qcm_Rare1aAlpha r = (qcm_Rare1aAlpha)0;r.issues=t.issues;if (t.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float v10234 = t.tx_energy_coverage.r;precise float v10235 = t.tx_energy_coverage.g;precise float v10236 = t.tx_energy_coverage.b;
    precise float v10237 = t.alpha_factor;precise float v4015 = t.coverage;
    precise float v15922 = v10234 + -1.0; // F18267
    precise float v15923 = v10235 + -1.0; // F18268
    precise float v15924 = v10236 + -1.0; // F18269
    precise float v15925 = v15922 * v4015; // F18270
    precise float v15926 = v15923 * v4015; // F18271
    precise float v15927 = v15924 * v4015; // F18272
    precise float v15928 = v15925 + 1.0; // F18273
    precise float v15929 = v15926 + 1.0; // F18274
    precise float v15930 = v15927 + 1.0; // F18275
    precise float v15931 = dot(float3(v15928, v15929, v15930),float3(0.3333333432674408, 0.3333333432674408, 0.3333333432674408)); // F18276
    precise float v15932 = v15931 * v10237; // F18277
    precise float v15933 = 1.0 - v15932; // F18278
    if (!qcm_rare1a_e_finite(v15922)||!qcm_rare1a_e_finite(v15923)||!qcm_rare1a_e_finite(v15924)||!qcm_rare1a_e_finite(v15925)||!qcm_rare1a_e_finite(v15926)||!qcm_rare1a_e_finite(v15927)||!qcm_rare1a_e_finite(v15928)||!qcm_rare1a_e_finite(v15929)||!qcm_rare1a_e_finite(v15930)||!qcm_rare1a_e_finite(v15931)||!qcm_rare1a_e_finite(v15932)||!qcm_rare1a_e_finite(v15933)) {r.issues=4u;return r;}
    r.value=v15933;r.computed=1u;return r;
}
// Pure FINAL packing leaf, not an editable final-RGB caller. Requires actual preceding own scene/fog/exposure consumers.
// No generic SceneComposite formula substitutes for these endpoints. Target1 is a 3-lane encoded packet.
qcm_Rare1aTargets qcm_rare1a_e_targets(float3 rgb_before_multiplier, float3 rgb_after_multiplier, float alpha18351, uint raw_r8z, qcm_Rare1aEGate terminal_gate) {
    qcm_Rare1aTargets r = (qcm_Rare1aTargets)0;r.issues=qcm_rare1a_e_gate(terminal_gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(rgb_before_multiplier)||!qcm_rare1a_e_finite3(rgb_after_multiplier)
        ||!qcm_rare1a_e_finite(alpha18351)) {r.issues=4u;return r;}
    precise float v18423 = rgb_before_multiplier.r;precise float v18428 = rgb_before_multiplier.g;precise float v18429 = rgb_before_multiplier.b;
    precise float v18430 = rgb_after_multiplier.r;precise float v18431 = rgb_after_multiplier.g;precise float v18432 = rgb_after_multiplier.b;
    precise float v18351 = alpha18351;
    precise float v18437 = 0.0;
    if (!(v18351>0.00006103515625)) {
        precise float v18435 = dot(float3(v18430, v18431, v18432),float3(0.29899999499320984, 0.5870000123977661, 0.11400000005960464)); // F21183
        if (!qcm_rare1a_e_finite(v18435)) {r.issues=4u;return r;}
        v18437=v18435;
    }
    precise float v18438 = v18351 * 0.99993896484375; // F21188
    precise float v18439 = 1.0 - v18438; // F21189
    if (!qcm_rare1a_e_finite(v18438)||!qcm_rare1a_e_finite(v18439)) {r.issues=4u;return r;}
    if (v18439<=0.0) {r.issues=8u;return r;} // Own1a Log zero/nonpositive not authorized.
    precise float v18440 = log2(v18439); // F21190
    precise float v18441 = v18440 * -0.6931471824645996; // F21191
    precise float v18442 = dot(float3(v18423, v18428, v18429),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F21192
    precise float v18443 = v18442 * v18351; // F21193
    precise float v18444 = min(v18430,32255.0); // F21194
    precise float v18445 = min(v18431,32255.0); // F21195
    precise float v18446 = min(v18432,32255.0); // F21196
    precise float v18447 = min(v18351,32255.0); // F21197
    if (!qcm_rare1a_e_finite(v18440)||!qcm_rare1a_e_finite(v18441)||!qcm_rare1a_e_finite(v18442)||!qcm_rare1a_e_finite(v18443)||!qcm_rare1a_e_finite(v18444)||!qcm_rare1a_e_finite(v18445)||!qcm_rare1a_e_finite(v18446)||!qcm_rare1a_e_finite(v18447)) {r.issues=4u;return r;}
    bool zero_rt0 = (raw_r8z&8192u)!=0u;
    precise float v18452 = select(zero_rt0, 0.0, v18444);precise float v18453 = select(zero_rt0, 0.0, v18445);precise float v18454 = select(zero_rt0, 0.0, v18446);
    r.target0=float4(v18452, v18453, v18454, v18447);r.target1=float3(v18443, v18441, v18437);
    r.computed=1u;return r;
}

// Own1a MATERIAL MIDDLE registered by this candidate finite source reference; original F11437..11834.
// Primitive snapshots below are original t11/t9 rows and scene fields, not completed lighting UI values.

qcm_Rare1aMInstanceRaw qcm_Rare1aMInstanceRaw_make(float value8, float value12, float value16, uint descriptor_index20, float4 colour32, float4 colour48, qcm_Rare1aEGate gate) { qcm_Rare1aMInstanceRaw result_struct = {value8, value12, value16, descriptor_index20, colour32, colour48, gate}; return result_struct; }

qcm_Rare1aMDescriptorRaw qcm_Rare1aMDescriptorRaw_make(uint row_index, float4 centre_radius0, uint2 packed16, qcm_Rare1aEGate gate) { qcm_Rare1aMDescriptorRaw result_struct = {row_index, centre_radius0, packed16, gate}; return result_struct; }

qcm_Rare1aMSceneRaw qcm_Rare1aMSceneRaw_make(float3 scene196xyz, float4 scene8, float4 scene7, qcm_Rare1aEGate gate) { qcm_Rare1aMSceneRaw result_struct = {scene196xyz, scene8, scene7, gate}; return result_struct; }
// Actual upstream material/geometry carriers, NOT editable completed values or implied recovered native inputs.





qcm_Rare1aMInstance qcm_rare1a_m_instance(qcm_Rare1aMInstanceRaw i, qcm_Rare1aMDescriptorRaw d, qcm_Rare1aMSceneRaw s, qcm_Rare1aMUpstream u) {
    qcm_Rare1aMInstance r = (qcm_Rare1aMInstance)0;
    r.issues=u.issues|qcm_rare1a_e_gate(i.gate,1u)|qcm_rare1a_e_gate(d.gate,1u)
        |qcm_rare1a_e_gate(s.gate,1u)|qcm_rare1a_e_gate(u.gate,1u);
    if (u.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    // Authored descriptor snapshot ownership: this row must be the actual original word index20.
    if (d.row_index!=i.descriptor_index20) {r.issues=32u;return r;}
    if (!qcm_rare1a_e_finite(i.value8)||!qcm_rare1a_e_finite(i.value12)||!qcm_rare1a_e_finite(i.value16)
        ||!qcm_rare1a_e_finite3(i.colour32.xyz)||!qcm_rare1a_e_finite(i.colour32.w)
        ||!qcm_rare1a_e_finite3(i.colour48.xyz)||!qcm_rare1a_e_finite(i.colour48.w)
        ||!qcm_rare1a_e_finite3(d.centre_radius0.xyz)||!qcm_rare1a_e_finite(d.centre_radius0.w)
        ||!qcm_rare1a_e_finite3(s.scene196xyz)||!qcm_rare1a_e_finite3(s.scene8.xyz)||!qcm_rare1a_e_finite(s.scene8.w)
        ||!qcm_rare1a_e_finite3(u.relative323)||!qcm_rare1a_e_finite3(u.normal6668)||!qcm_rare1a_e_finite3(u.cd5971)) {r.issues=4u;return r;}
    precise float v9860 = i.value8;precise float v9862 = i.value12;precise float v9864 = i.value16;
    precise float v9868 = i.colour32.x;precise float v9869 = i.colour32.y;precise float v9870 = i.colour32.z;precise float v9871 = i.colour32.w;
    precise float v9878 = d.centre_radius0.x;precise float v9879 = d.centre_radius0.y;precise float v9880 = d.centre_radius0.z;precise float v9881 = d.centre_radius0.w;
    uint v9883 = d.packed16.x;uint v9884 = d.packed16.y;
    precise float v9911 = s.scene196xyz.x;precise float v9912 = s.scene196xyz.y;precise float v9913 = s.scene196xyz.z;
    precise float v323 = u.relative323.x;precise float v324 = u.relative323.y;precise float v325 = u.relative323.z;
    precise float v6668 = u.normal6668.x;precise float v6669 = u.normal6668.y;precise float v6670 = u.normal6668.z;
    precise float v5971 = u.cd5971.x;precise float v5972 = u.cd5971.y;precise float v5973 = u.cd5971.z;
    precise float v9931 = s.scene8.x;precise float v9933 = s.scene8.y;precise float v9937 = s.scene8.z;precise float v9939 = s.scene8.w;
    uint v9885 = v9883&2097151u; // F11463
    precise float v9886 = float(v9885); // F11464
    uint v9887 = v9883>>21u; // F11465
    uint v9888 = v9884<<11u; // F11466
    uint v9889 = v9888&2095104u; // F11467
    uint v9890 = v9889|v9887; // F11468
    precise float v9891 = float(v9890); // F11469
    uint v9892 = v9884>>10u; // F11470
    uint v9893 = v9892&2097151u; // F11471
    precise float v9894 = float(v9893); // F11472
    if (2097151.0==0.0) {r.issues=8u;return r;}
    precise float v9895 = v9886 / 2097151.0; // F11473
    if (!qcm_rare1a_e_finite(v9895)) {r.issues=4u;return r;}
    if (2097151.0==0.0) {r.issues=8u;return r;}
    precise float v9896 = v9891 / 2097151.0; // F11474
    if (!qcm_rare1a_e_finite(v9896)) {r.issues=4u;return r;}
    if (2097151.0==0.0) {r.issues=8u;return r;}
    precise float v9897 = v9894 / 2097151.0; // F11475
    if (!qcm_rare1a_e_finite(v9897)) {r.issues=4u;return r;}
    precise float v9898 = v9895 * 2.0; // F11476
    if (!qcm_rare1a_e_finite(v9898)) {r.issues=4u;return r;}
    precise float v9899 = v9896 * 2.0; // F11477
    if (!qcm_rare1a_e_finite(v9899)) {r.issues=4u;return r;}
    precise float v9900 = v9897 * 2.0; // F11478
    if (!qcm_rare1a_e_finite(v9900)) {r.issues=4u;return r;}
    precise float v9901 = v9898 + -1.0; // F11479
    if (!qcm_rare1a_e_finite(v9901)) {r.issues=4u;return r;}
    precise float v9902 = v9899 + -1.0; // F11480
    if (!qcm_rare1a_e_finite(v9902)) {r.issues=4u;return r;}
    precise float v9903 = v9900 + -1.0; // F11481
    if (!qcm_rare1a_e_finite(v9903)) {r.issues=4u;return r;}
    precise float v9904 = v9881 * v9901; // F11482
    if (!qcm_rare1a_e_finite(v9904)) {r.issues=4u;return r;}
    precise float v9905 = v9881 * v9902; // F11483
    if (!qcm_rare1a_e_finite(v9905)) {r.issues=4u;return r;}
    precise float v9906 = v9881 * v9903; // F11484
    if (!qcm_rare1a_e_finite(v9906)) {r.issues=4u;return r;}
    precise float v9907 = v9878 + v9904; // F11485
    if (!qcm_rare1a_e_finite(v9907)) {r.issues=4u;return r;}
    precise float v9908 = v9879 + v9905; // F11486
    if (!qcm_rare1a_e_finite(v9908)) {r.issues=4u;return r;}
    precise float v9909 = v9880 + v9906; // F11487
    if (!qcm_rare1a_e_finite(v9909)) {r.issues=4u;return r;}
    precise float v9914 = v9907 - v9911; // F11492
    if (!qcm_rare1a_e_finite(v9914)) {r.issues=4u;return r;}
    precise float v9915 = v9908 - v9912; // F11493
    if (!qcm_rare1a_e_finite(v9915)) {r.issues=4u;return r;}
    precise float v9916 = v9909 - v9913; // F11494
    if (!qcm_rare1a_e_finite(v9916)) {r.issues=4u;return r;}
    precise float v9917 = v9914 - v323; // F11495
    if (!qcm_rare1a_e_finite(v9917)) {r.issues=4u;return r;}
    precise float v9918 = v9915 - v324; // F11496
    if (!qcm_rare1a_e_finite(v9918)) {r.issues=4u;return r;}
    precise float v9919 = v9916 - v325; // F11497
    if (!qcm_rare1a_e_finite(v9919)) {r.issues=4u;return r;}
    precise float v9920 = v9917 * v9917; // F11498
    if (!qcm_rare1a_e_finite(v9920)) {r.issues=4u;return r;}
    precise float v9921 = v9918 * v9918; // F11499
    if (!qcm_rare1a_e_finite(v9921)) {r.issues=4u;return r;}
    precise float v9922 = v9921 + v9920; // F11500
    if (!qcm_rare1a_e_finite(v9922)) {r.issues=4u;return r;}
    precise float v9923 = v9919 * v9919; // F11501
    if (!qcm_rare1a_e_finite(v9923)) {r.issues=4u;return r;}
    precise float v9924 = v9922 + v9923; // F11502
    if (!qcm_rare1a_e_finite(v9924)) {r.issues=4u;return r;}
    if (v9924<0.0) {r.issues=8u;return r;}
    precise float v9925 = sqrt(v9924); // F11503
    if (!qcm_rare1a_e_finite(v9925)) {r.issues=4u;return r;}
    precise float v9926 = v9881 * 2.0; // F11504
    if (!qcm_rare1a_e_finite(v9926)) {r.issues=4u;return r;}
    if (v9926==0.0) {r.issues=8u;return r;}
    precise float v9927 = v9925 / v9926; // F11505
    if (!qcm_rare1a_e_finite(v9927)) {r.issues=4u;return r;}
    precise float v9928 = 1.0 - v9927; // F11506
    if (!qcm_rare1a_e_finite(v9928)) {r.issues=4u;return r;}
    precise float v9929 = clamp(v9928,0.0,1.0); // F11507
    if (!qcm_rare1a_e_finite(v9929)) {r.issues=4u;return r;}
    precise float v9932 = v9931 * v9929; // F11510
    if (!qcm_rare1a_e_finite(v9932)) {r.issues=4u;return r;}
    precise float v9934 = v9932 + v9933; // F11512
    if (!qcm_rare1a_e_finite(v9934)) {r.issues=4u;return r;}
    precise float v9935 = clamp(v9934,0.0,1.0); // F11513
    if (!qcm_rare1a_e_finite(v9935)) {r.issues=4u;return r;}
    precise float v9936 = dot(float3(0.0, 0.0, 1.0),float3(v6668, v6669, v6670)); // F11514
    if (!qcm_rare1a_e_finite(v9936)) {r.issues=4u;return r;}
    precise float v9938 = v9936 * v9937; // F11516
    if (!qcm_rare1a_e_finite(v9938)) {r.issues=4u;return r;}
    precise float v9940 = v9938 + v9939; // F11518
    if (!qcm_rare1a_e_finite(v9940)) {r.issues=4u;return r;}
    precise float v9941 = clamp(v9940,0.0,1.0); // F11519
    if (!qcm_rare1a_e_finite(v9941)) {r.issues=4u;return r;}
    precise float v9942 = v9941 * v9935; // F11520
    if (!qcm_rare1a_e_finite(v9942)) {r.issues=4u;return r;}
    precise float v9943 = v9942 * v9860; // F11521
    if (!qcm_rare1a_e_finite(v9943)) {r.issues=4u;return r;}
    precise float v9944 = v9942 * v9864; // F11522
    if (!qcm_rare1a_e_finite(v9944)) {r.issues=4u;return r;}
    precise float v9945 = dot(float3(v5971, v5972, v5973),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F11523
    if (!qcm_rare1a_e_finite(v9945)) {r.issues=4u;return r;}
    precise float v9956 = 1.0;precise float v9957 = 1.0;precise float v9958 = 1.0;
    if (v9945>1.1899999918796311e-07) { // F11524..11540 original positive-luminance branch/phi
    if (v9945==0.0) {r.issues=8u;return r;}
    precise float v9948 = 1.0 / v9945; // F11528
    if (!qcm_rare1a_e_finite(v9948)) {r.issues=4u;return r;}
    precise float v9949 = v9948 * v5971; // F11529
    if (!qcm_rare1a_e_finite(v9949)) {r.issues=4u;return r;}
    precise float v9950 = v9948 * v5972; // F11530
    if (!qcm_rare1a_e_finite(v9950)) {r.issues=4u;return r;}
    precise float v9951 = v9948 * v5973; // F11531
    if (!qcm_rare1a_e_finite(v9951)) {r.issues=4u;return r;}
    precise float v9952 = clamp(v9949,0.0,1.0); // F11532
    if (!qcm_rare1a_e_finite(v9952)) {r.issues=4u;return r;}
    precise float v9953 = clamp(v9950,0.0,1.0); // F11533
    if (!qcm_rare1a_e_finite(v9953)) {r.issues=4u;return r;}
    precise float v9954 = clamp(v9951,0.0,1.0); // F11534
    if (!qcm_rare1a_e_finite(v9954)) {r.issues=4u;return r;}
    v9956=v9952;v9957=v9953;v9958=v9954;
    }
    precise float v9959 = v9868 - v9956; // F11541
    if (!qcm_rare1a_e_finite(v9959)) {r.issues=4u;return r;}
    precise float v9960 = v9869 - v9957; // F11542
    if (!qcm_rare1a_e_finite(v9960)) {r.issues=4u;return r;}
    precise float v9961 = v9870 - v9958; // F11543
    if (!qcm_rare1a_e_finite(v9961)) {r.issues=4u;return r;}
    precise float v9962 = v9959 * v9871; // F11544
    if (!qcm_rare1a_e_finite(v9962)) {r.issues=4u;return r;}
    precise float v9963 = v9960 * v9871; // F11545
    if (!qcm_rare1a_e_finite(v9963)) {r.issues=4u;return r;}
    precise float v9964 = v9961 * v9871; // F11546
    if (!qcm_rare1a_e_finite(v9964)) {r.issues=4u;return r;}
    precise float v9965 = v9962 + v9956; // F11547
    if (!qcm_rare1a_e_finite(v9965)) {r.issues=4u;return r;}
    precise float v9966 = v9963 + v9957; // F11548
    if (!qcm_rare1a_e_finite(v9966)) {r.issues=4u;return r;}
    precise float v9967 = v9964 + v9958; // F11549
    if (!qcm_rare1a_e_finite(v9967)) {r.issues=4u;return r;}
    r.influence9943=v9943;r.influence9944=v9944;r.colour9965=float3(v9965, v9966, v9967);
    r.instance12=v9862;r.colour48=i.colour48;r.computed=1u;return r;
}
qcm_Rare1aMResponse qcm_rare1a_m_response(qcm_Rare1aMInstance i, qcm_Rare1aMSceneRaw s, qcm_Rare1aMUpstream u, qcm_Rare1aENv nv, qcm_Rare1aViewFresnel view) {
    qcm_Rare1aMResponse r = (qcm_Rare1aMResponse)0;r.issues=i.issues|u.issues|nv.issues|view.issues|qcm_rare1a_e_gate(s.gate,1u);
    if (i.computed!=1u||u.computed!=1u||nv.computed!=1u||view.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(s.scene7.xyz)||!qcm_rare1a_e_finite3(u.reflection7267)
        ||!qcm_rare1a_e_finite3(u.additive4002)||!qcm_rare1a_e_finite(u.roughness_inverse6706)
        ||!qcm_rare1a_e_finite(u.material5978)||!qcm_rare1a_e_finite(u.material5403)
        ||!qcm_rare1a_e_finite(nv.value)||!qcm_rare1a_e_finite(view.value)||!qcm_rare1a_e_finite(view.nv_word_float)) {r.issues=4u;return r;}
    // Original NV is a SAT output. This check states the source cut, not a new caller operand.
    if (nv.value<0.0||nv.value>1.0) {r.issues=8u;return r;}
    precise float v9994 = s.scene7.x;precise float v7267 = u.reflection7267.x;precise float v7268 = u.reflection7267.y;precise float v7269 = u.reflection7267.z;
    precise float v9943 = i.influence9943;precise float v9944 = i.influence9944;precise float v9993 = view.value;precise float v9988 = view.nv_word_float;
    precise float v9965 = i.colour9965.x;precise float v9966 = i.colour9965.y;precise float v9967 = i.colour9965.z;
    precise float v4002 = u.additive4002.x;precise float v4003 = u.additive4002.y;precise float v4004 = u.additive4002.z;
    precise float v6754 = nv.value;precise float v6706 = u.roughness_inverse6706;precise float v5978 = u.material5978;precise float v5403 = u.material5403;
    precise float v9873 = i.colour48.x;precise float v9874 = i.colour48.y;precise float v9875 = i.colour48.z;precise float v9876 = i.colour48.w;
    precise float v9995 = 1.0 - v7267; // F11577
    if (!qcm_rare1a_e_finite(v9995)) {r.issues=4u;return r;}
    precise float v9996 = 1.0 - v7268; // F11578
    if (!qcm_rare1a_e_finite(v9996)) {r.issues=4u;return r;}
    precise float v9997 = 1.0 - v7269; // F11579
    if (!qcm_rare1a_e_finite(v9997)) {r.issues=4u;return r;}
    precise float v9998 = v9994 * v9995; // F11580
    if (!qcm_rare1a_e_finite(v9998)) {r.issues=4u;return r;}
    precise float v9999 = v9994 * v9996; // F11581
    if (!qcm_rare1a_e_finite(v9999)) {r.issues=4u;return r;}
    precise float v10000 = v9994 * v9997; // F11582
    if (!qcm_rare1a_e_finite(v10000)) {r.issues=4u;return r;}
    precise float v10001 = v9998 + v7267; // F11583
    if (!qcm_rare1a_e_finite(v10001)) {r.issues=4u;return r;}
    precise float v10002 = v9999 + v7268; // F11584
    if (!qcm_rare1a_e_finite(v10002)) {r.issues=4u;return r;}
    precise float v10003 = v10000 + v7269; // F11585
    if (!qcm_rare1a_e_finite(v10003)) {r.issues=4u;return r;}
    precise float v10004 = v9943 * v9993; // F11586
    if (!qcm_rare1a_e_finite(v10004)) {r.issues=4u;return r;}
    precise float v10005 = v10004 * v9965; // F11587
    if (!qcm_rare1a_e_finite(v10005)) {r.issues=4u;return r;}
    precise float v10006 = v10005 * v10001; // F11588
    if (!qcm_rare1a_e_finite(v10006)) {r.issues=4u;return r;}
    precise float v10007 = v10004 * v9966; // F11589
    if (!qcm_rare1a_e_finite(v10007)) {r.issues=4u;return r;}
    precise float v10008 = v10007 * v10002; // F11590
    if (!qcm_rare1a_e_finite(v10008)) {r.issues=4u;return r;}
    precise float v10009 = v10004 * v9967; // F11591
    if (!qcm_rare1a_e_finite(v10009)) {r.issues=4u;return r;}
    precise float v10010 = v10009 * v10003; // F11592
    if (!qcm_rare1a_e_finite(v10010)) {r.issues=4u;return r;}
    precise float v10011 = v10006 + v4002; // F11593
    if (!qcm_rare1a_e_finite(v10011)) {r.issues=4u;return r;}
    precise float v10012 = v10008 + v4003; // F11594
    if (!qcm_rare1a_e_finite(v10012)) {r.issues=4u;return r;}
    precise float v10013 = v10010 + v4004; // F11595
    if (!qcm_rare1a_e_finite(v10013)) {r.issues=4u;return r;}
    precise float v10014 = v6754 * 0.5; // F11596
    if (!qcm_rare1a_e_finite(v10014)) {r.issues=4u;return r;}
    precise float v10015 = v10014 + 0.5; // F11597
    if (!qcm_rare1a_e_finite(v10015)) {r.issues=4u;return r;}
    precise float v10016 = v6706 * v6706; // F11598
    if (!qcm_rare1a_e_finite(v10016)) {r.issues=4u;return r;}
    int v10017 = asint(v10015); // F11599
    int v10018 = v10017 >> 1u; // F11600
    if (v10018>1614995978) {r.issues=8u;return r;}
    int v10019 = v10018 + 532487669; // F11601
    precise float v10020 = asfloat(v10019); // F11602
    if (!qcm_rare1a_e_finite(v10020)) {r.issues=4u;return r;}
    precise float v10021 = v6706 * 1.600000023841858; // F11603
    if (!qcm_rare1a_e_finite(v10021)) {r.issues=4u;return r;}
    precise float v10022 = 1.25 - v10021; // F11604
    if (!qcm_rare1a_e_finite(v10022)) {r.issues=4u;return r;}
    precise float v10023 = v6706 * 0.20000000298023224; // F11605
    if (!qcm_rare1a_e_finite(v10023)) {r.issues=4u;return r;}
    precise float v10024 = 0.550000011920929 - v10023; // F11606
    if (!qcm_rare1a_e_finite(v10024)) {r.issues=4u;return r;}
    precise float v10025 = max(v10024,v10022); // F11607
    if (!qcm_rare1a_e_finite(v10025)) {r.issues=4u;return r;}
    precise float v10026 = v10016 * 4.0; // F11608
    if (!qcm_rare1a_e_finite(v10026)) {r.issues=4u;return r;}
    precise float v10027 = min(v10026,1.0); // F11609
    if (!qcm_rare1a_e_finite(v10027)) {r.issues=4u;return r;}
    precise float v10028 = v10027 + v10020; // F11610
    if (!qcm_rare1a_e_finite(v10028)) {r.issues=4u;return r;}
    precise float v10029 = v10028 * v10025; // F11611
    if (!qcm_rare1a_e_finite(v10029)) {r.issues=4u;return r;}
    precise float v10030 = v10020 + 0.02500000037252903; // F11612
    if (!qcm_rare1a_e_finite(v10030)) {r.issues=4u;return r;}
    if (v10030==0.0) {r.issues=8u;return r;}
    precise float v10031 = v10029 / v10030; // F11613
    if (!qcm_rare1a_e_finite(v10031)) {r.issues=4u;return r;}
    precise float v10032 = v10031 * v10015; // F11614
    if (!qcm_rare1a_e_finite(v10032)) {r.issues=4u;return r;}
    precise float v10033 = v9988 * 5.0; // F11615
    if (!qcm_rare1a_e_finite(v10033)) {r.issues=4u;return r;}
    precise float v10034 = v10033 + -4261169664.0; // F11616
    if (!qcm_rare1a_e_finite(v10034)) {r.issues=4u;return r;}
    if (!qcm_rare1a_e_finite(v10034)) {r.issues=4u;return r;}
    if (v10034 < -2147483648.0||v10034 >= 2147483648.0) {r.issues=8u;return r;}
    int v10035 = int(v10034); // F11617
    precise float v10036 = asfloat(v10035); // F11618
    if (!qcm_rare1a_e_finite(v10036)) {r.issues=4u;return r;}
    precise float v10037 = clamp(v10036,0.0,1.0); // F11619
    if (!qcm_rare1a_e_finite(v10037)) {r.issues=4u;return r;}
    precise float v10038 = 1.0 - v10037; // F11620
    if (!qcm_rare1a_e_finite(v10038)) {r.issues=4u;return r;}
    precise float v10039 = v10038 * 1.0499999523162842; // F11621
    if (!qcm_rare1a_e_finite(v10039)) {r.issues=4u;return r;}
    precise float v10040 = v10032 - v10039; // F11622
    if (!qcm_rare1a_e_finite(v10040)) {r.issues=4u;return r;}
    precise float v10041 = v10040 * v6706; // F11623
    if (!qcm_rare1a_e_finite(v10041)) {r.issues=4u;return r;}
    precise float v10042 = v10016 * 0.3799999952316284; // F11624
    if (!qcm_rare1a_e_finite(v10042)) {r.issues=4u;return r;}
    precise float v10043 = v10039 + v10042; // F11625
    if (!qcm_rare1a_e_finite(v10043)) {r.issues=4u;return r;}
    precise float v10044 = v10043 + v10041; // F11626
    if (!qcm_rare1a_e_finite(v10044)) {r.issues=4u;return r;}
    precise float v10045 = 1.0 - v10044; // F11627
    if (!qcm_rare1a_e_finite(v10045)) {r.issues=4u;return r;}
    precise float v10046 = v10045 * v5978; // F11628
    if (!qcm_rare1a_e_finite(v10046)) {r.issues=4u;return r;}
    precise float v10047 = v10046 + v10044; // F11629
    if (!qcm_rare1a_e_finite(v10047)) {r.issues=4u;return r;}
    precise float v10056 = 0.0;
    if (v5403>0.0) { // F11630..11642 original branch only
    precise float v10050 = v6754 * 0.8869420289993286; // F11634
    if (!qcm_rare1a_e_finite(v10050)) {r.issues=4u;return r;}
    precise float v10051 = v10050 + 0.03344950079917908; // F11635
    if (!qcm_rare1a_e_finite(v10051)) {r.issues=4u;return r;}
    precise float v10052 = v10051 * v6754; // F11636
    if (!qcm_rare1a_e_finite(v10052)) {r.issues=4u;return r;}
    precise float v10053 = v10052 + 0.018632199615240097; // F11637
    if (!qcm_rare1a_e_finite(v10053)) {r.issues=4u;return r;}
    precise float v10054 = v10053 * v5403; // F11638
    if (!qcm_rare1a_e_finite(v10054)) {r.issues=4u;return r;}
    v10056=v10054;
    }
    precise float v10057 = v9873 + -1.0; // F11643
    if (!qcm_rare1a_e_finite(v10057)) {r.issues=4u;return r;}
    precise float v10058 = v9874 + -1.0; // F11644
    if (!qcm_rare1a_e_finite(v10058)) {r.issues=4u;return r;}
    precise float v10059 = v9875 + -1.0; // F11645
    if (!qcm_rare1a_e_finite(v10059)) {r.issues=4u;return r;}
    precise float v10060 = v10057 * v9876; // F11646
    if (!qcm_rare1a_e_finite(v10060)) {r.issues=4u;return r;}
    precise float v10061 = v10058 * v9876; // F11647
    if (!qcm_rare1a_e_finite(v10061)) {r.issues=4u;return r;}
    precise float v10062 = v10059 * v9876; // F11648
    if (!qcm_rare1a_e_finite(v10062)) {r.issues=4u;return r;}
    precise float v10063 = v10060 + 1.0; // F11649
    if (!qcm_rare1a_e_finite(v10063)) {r.issues=4u;return r;}
    precise float v10064 = v10061 + 1.0; // F11650
    if (!qcm_rare1a_e_finite(v10064)) {r.issues=4u;return r;}
    precise float v10065 = v10062 + 1.0; // F11651
    if (!qcm_rare1a_e_finite(v10065)) {r.issues=4u;return r;}
    precise float v10066 = v9944 + 1.0; // F11652
    if (!qcm_rare1a_e_finite(v10066)) {r.issues=4u;return r;}
    precise float v10067 = v10066 * v10063; // F11653
    if (!qcm_rare1a_e_finite(v10067)) {r.issues=4u;return r;}
    precise float v10068 = v10066 * v10064; // F11654
    if (!qcm_rare1a_e_finite(v10068)) {r.issues=4u;return r;}
    precise float v10069 = v10066 * v10065; // F11655
    if (!qcm_rare1a_e_finite(v10069)) {r.issues=4u;return r;}
    precise float v10070 = 1.0 - v10067; // F11656
    if (!qcm_rare1a_e_finite(v10070)) {r.issues=4u;return r;}
    precise float v10071 = 1.0 - v10068; // F11657
    if (!qcm_rare1a_e_finite(v10071)) {r.issues=4u;return r;}
    precise float v10072 = 1.0 - v10069; // F11658
    if (!qcm_rare1a_e_finite(v10072)) {r.issues=4u;return r;}
    precise float v10073 = v9994 * v10070; // F11659
    if (!qcm_rare1a_e_finite(v10073)) {r.issues=4u;return r;}
    precise float v10074 = v9994 * v10071; // F11660
    if (!qcm_rare1a_e_finite(v10074)) {r.issues=4u;return r;}
    precise float v10075 = v9994 * v10072; // F11661
    if (!qcm_rare1a_e_finite(v10075)) {r.issues=4u;return r;}
    precise float v10076 = v10073 + v10067; // F11662
    if (!qcm_rare1a_e_finite(v10076)) {r.issues=4u;return r;}
    precise float v10077 = v10074 + v10068; // F11663
    if (!qcm_rare1a_e_finite(v10077)) {r.issues=4u;return r;}
    precise float v10078 = v10075 + v10069; // F11664
    if (!qcm_rare1a_e_finite(v10078)) {r.issues=4u;return r;}
    precise float v10079 = v9994 * v9944; // F11665
    if (!qcm_rare1a_e_finite(v10079)) {r.issues=4u;return r;}
    precise float v10080 = v10079 * v10063; // F11666
    if (!qcm_rare1a_e_finite(v10080)) {r.issues=4u;return r;}
    precise float v10081 = v10079 * v10064; // F11667
    if (!qcm_rare1a_e_finite(v10081)) {r.issues=4u;return r;}
    precise float v10082 = v10079 * v10065; // F11668
    if (!qcm_rare1a_e_finite(v10082)) {r.issues=4u;return r;}
    r.emission10011=float3(v10011, v10012, v10013);r.coefficient10047=v10047;r.extra10056=v10056;
    r.colour10076=float3(v10076, v10077, v10078);r.additive10080=float3(v10080, v10081, v10082);
    r.computed=1u;return r;
}
qcm_Rare1aMBasis qcm_rare1a_m_basis(qcm_Rare1aMResponse response, qcm_Rare1aAmount amount, qcm_Rare1aMUpstream u) {
    qcm_Rare1aMBasis r = (qcm_Rare1aMBasis)0;r.issues=response.issues|amount.issues|u.issues;
    if (response.computed!=1u||amount.computed!=1u||u.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float v10047 = response.coefficient10047;precise float v10056 = response.extra10056;
    precise float v10076 = response.colour10076.x;precise float v10077 = response.colour10076.y;precise float v10078 = response.colour10076.z;
    precise float v10080 = response.additive10080.x;precise float v10081 = response.additive10080.y;precise float v10082 = response.additive10080.z;
    precise float v7267 = u.reflection7267.x;precise float v7268 = u.reflection7267.y;precise float v7269 = u.reflection7267.z;
    precise float v10109 = amount.energy;
    precise float v10110 = v10047 * v10076; // F11696
    if (!qcm_rare1a_e_finite(v10110)) {r.issues=4u;return r;}
    precise float v10111 = v10047 * v10077; // F11697
    if (!qcm_rare1a_e_finite(v10111)) {r.issues=4u;return r;}
    precise float v10112 = v10047 * v10078; // F11698
    if (!qcm_rare1a_e_finite(v10112)) {r.issues=4u;return r;}
    precise float v10113 = v10056 + v10110; // F11699
    if (!qcm_rare1a_e_finite(v10113)) {r.issues=4u;return r;}
    precise float v10114 = v10056 + v10111; // F11700
    if (!qcm_rare1a_e_finite(v10114)) {r.issues=4u;return r;}
    precise float v10115 = v10056 + v10112; // F11701
    if (!qcm_rare1a_e_finite(v10115)) {r.issues=4u;return r;}
    precise float v10116 = v10113 * v7267; // F11702
    if (!qcm_rare1a_e_finite(v10116)) {r.issues=4u;return r;}
    precise float v10117 = v10114 * v7268; // F11703
    if (!qcm_rare1a_e_finite(v10117)) {r.issues=4u;return r;}
    precise float v10118 = v10115 * v7269; // F11704
    if (!qcm_rare1a_e_finite(v10118)) {r.issues=4u;return r;}
    precise float v10119 = v10116 * v10109; // F11705
    if (!qcm_rare1a_e_finite(v10119)) {r.issues=4u;return r;}
    precise float v10120 = v10117 * v10109; // F11706
    if (!qcm_rare1a_e_finite(v10120)) {r.issues=4u;return r;}
    precise float v10121 = v10118 * v10109; // F11707
    if (!qcm_rare1a_e_finite(v10121)) {r.issues=4u;return r;}
    precise float v10122 = v10119 + v10080; // F11708
    if (!qcm_rare1a_e_finite(v10122)) {r.issues=4u;return r;}
    precise float v10123 = v10120 + v10081; // F11709
    if (!qcm_rare1a_e_finite(v10123)) {r.issues=4u;return r;}
    precise float v10124 = v10121 + v10082; // F11710
    if (!qcm_rare1a_e_finite(v10124)) {r.issues=4u;return r;}
    r.rgb10122=float3(v10122, v10123, v10124);r.computed=1u;return r;
}
qcm_Rare1aMDistribution qcm_rare1a_m_distribution(qcm_Rare1aMBasis basis, qcm_Rare1aMResponse response, qcm_Rare1aAmount amount, qcm_Rare1aEnergy energy, qcm_Rare1aMUpstream u, qcm_Rare1aENv nv, qcm_Rare1aBeer tx5397, qcm_Rare1aCoverage coverage4015, uint4 raw_r8, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aMDistribution r = (qcm_Rare1aMDistribution)0;
    r.issues=basis.issues|response.issues|amount.issues|energy.issues|u.issues|nv.issues|tx5397.issues|coverage4015.issues
        |qcm_rare1a_e_gate(raw_gate,2u);
    if (basis.computed!=1u||response.computed!=1u||amount.computed!=1u||energy.computed!=1u||u.computed!=1u
        ||nv.computed!=1u||tx5397.computed!=1u||coverage4015.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    // Actual38 source domain: energy20 clear, Beer22 set; other raw branches remain unsupported.
    if ((raw_r8.z&1048576u)!=0u||(raw_r8.y&4194304u)==0u) {r.issues=16u;return r;}
    qcm_Rare1aBeer beer = qcm_rare1a_view_beer(tx5397.value,nv.value); // F11718..11731 each original operation once
    r.issues|=beer.issues;if (beer.computed!=1u) {r.issues|=1u;}if (r.issues!=0u) {return r;}
    precise float v10145 = beer.value.x;precise float v10146 = beer.value.y;precise float v10147 = beer.value.z;
    precise float v10109 = amount.energy;precise float v4015 = coverage4015.value;
    precise float v10148 = v10145 * v10109; // F11738
    if (!qcm_rare1a_e_finite(v10148)) {r.issues=4u;return r;}
    precise float v10149 = v10146 * v10109; // F11739
    if (!qcm_rare1a_e_finite(v10149)) {r.issues=4u;return r;}
    precise float v10150 = v10147 * v10109; // F11740
    if (!qcm_rare1a_e_finite(v10150)) {r.issues=4u;return r;}
    precise float v10151 = v10148 + -1.0; // F11741
    if (!qcm_rare1a_e_finite(v10151)) {r.issues=4u;return r;}
    precise float v10152 = v10149 + -1.0; // F11742
    if (!qcm_rare1a_e_finite(v10152)) {r.issues=4u;return r;}
    precise float v10153 = v10150 + -1.0; // F11743
    if (!qcm_rare1a_e_finite(v10153)) {r.issues=4u;return r;}
    precise float v10154 = v10151 * v4015; // F11744
    if (!qcm_rare1a_e_finite(v10154)) {r.issues=4u;return r;}
    precise float v10155 = v10152 * v4015; // F11745
    if (!qcm_rare1a_e_finite(v10155)) {r.issues=4u;return r;}
    precise float v10156 = v10153 * v4015; // F11746
    if (!qcm_rare1a_e_finite(v10156)) {r.issues=4u;return r;}
    precise float v10157 = v10154 + 1.0; // F11747
    if (!qcm_rare1a_e_finite(v10157)) {r.issues=4u;return r;}
    precise float v10158 = v10155 + 1.0; // F11748
    if (!qcm_rare1a_e_finite(v10158)) {r.issues=4u;return r;}
    precise float v10159 = v10156 + 1.0; // F11749
    if (!qcm_rare1a_e_finite(v10159)) {r.issues=4u;return r;}

    precise float v9856 = u.selected9856.x;precise float v9857 = u.selected9856.y;precise float v9858 = u.selected9856.z;
    precise float v7328 = energy.rgb.x;precise float v7329 = energy.rgb.y;precise float v7330 = energy.rgb.z;
    precise float v10108 = amount.retain;precise float v10103 = amount.weighted_side.x;precise float v10105 = amount.weighted_side.y;precise float v10107 = amount.weighted_side.z;
    precise float v7332 = energy.reciprocal_gain;precise float v5965 = u.f0_selected.x;precise float v5966 = u.f0_selected.y;precise float v6752 = u.f0_selected.z;
    precise float v10122 = basis.rgb10122.x;precise float v10123 = basis.rgb10122.y;precise float v10124 = basis.rgb10122.z;
    precise float v10011 = response.emission10011.x;precise float v10012 = response.emission10011.y;precise float v10013 = response.emission10011.z;
    precise float v10160 = v9856 * v7328; // F11750
    if (!qcm_rare1a_e_finite(v10160)) {r.issues=4u;return r;}
    precise float v10161 = v10160 * v10108; // F11751
    if (!qcm_rare1a_e_finite(v10161)) {r.issues=4u;return r;}
    precise float v10162 = v9857 * v7329; // F11752
    if (!qcm_rare1a_e_finite(v10162)) {r.issues=4u;return r;}
    precise float v10163 = v10162 * v10108; // F11753
    if (!qcm_rare1a_e_finite(v10163)) {r.issues=4u;return r;}
    precise float v10164 = v9858 * v7330; // F11754
    if (!qcm_rare1a_e_finite(v10164)) {r.issues=4u;return r;}
    precise float v10165 = v10164 * v10108; // F11755
    if (!qcm_rare1a_e_finite(v10165)) {r.issues=4u;return r;}
    precise float v10166 = v10161 + v10103; // F11756
    if (!qcm_rare1a_e_finite(v10166)) {r.issues=4u;return r;}
    precise float v10167 = v10163 + v10105; // F11757
    if (!qcm_rare1a_e_finite(v10167)) {r.issues=4u;return r;}
    precise float v10168 = v10165 + v10107; // F11758
    if (!qcm_rare1a_e_finite(v10168)) {r.issues=4u;return r;}
    precise float v10169 = v7332 * v5965; // F11759
    if (!qcm_rare1a_e_finite(v10169)) {r.issues=4u;return r;}
    precise float v10170 = v7332 * v5966; // F11760
    if (!qcm_rare1a_e_finite(v10170)) {r.issues=4u;return r;}
    precise float v10171 = v7332 * v6752; // F11761
    if (!qcm_rare1a_e_finite(v10171)) {r.issues=4u;return r;}
    precise float v10172 = v10169 + 1.0; // F11762
    if (!qcm_rare1a_e_finite(v10172)) {r.issues=4u;return r;}
    precise float v10173 = v10170 + 1.0; // F11763
    if (!qcm_rare1a_e_finite(v10173)) {r.issues=4u;return r;}
    precise float v10174 = v10171 + 1.0; // F11764
    if (!qcm_rare1a_e_finite(v10174)) {r.issues=4u;return r;}
    precise float v10175 = v10166 * v10172; // F11765
    if (!qcm_rare1a_e_finite(v10175)) {r.issues=4u;return r;}
    precise float v10176 = v10167 * v10173; // F11766
    if (!qcm_rare1a_e_finite(v10176)) {r.issues=4u;return r;}
    precise float v10177 = v10168 * v10174; // F11767
    if (!qcm_rare1a_e_finite(v10177)) {r.issues=4u;return r;}
    precise float v10178 = v10122 * v4015; // F11768
    if (!qcm_rare1a_e_finite(v10178)) {r.issues=4u;return r;}
    precise float v10179 = v10123 * v4015; // F11769
    if (!qcm_rare1a_e_finite(v10179)) {r.issues=4u;return r;}
    precise float v10180 = v10124 * v4015; // F11770
    if (!qcm_rare1a_e_finite(v10180)) {r.issues=4u;return r;}
    precise float v10181 = v10011 + v10175; // F11771
    if (!qcm_rare1a_e_finite(v10181)) {r.issues=4u;return r;}
    precise float v10182 = v10181 * v4015; // F11772
    if (!qcm_rare1a_e_finite(v10182)) {r.issues=4u;return r;}
    precise float v10183 = v10012 + v10176; // F11773
    if (!qcm_rare1a_e_finite(v10183)) {r.issues=4u;return r;}
    precise float v10184 = v10183 * v4015; // F11774
    if (!qcm_rare1a_e_finite(v10184)) {r.issues=4u;return r;}
    precise float v10185 = v10013 + v10177; // F11775
    if (!qcm_rare1a_e_finite(v10185)) {r.issues=4u;return r;}
    precise float v10186 = v10185 * v4015; // F11776
    if (!qcm_rare1a_e_finite(v10186)) {r.issues=4u;return r;}

    precise float v6706 = u.roughness_inverse6706;precise float v5394 = u.cd5394.x;precise float v5395 = u.cd5394.y;precise float v5396 = u.cd5394.z;
    precise float v10188 = v6706 * v4015; // F11780
    if (!qcm_rare1a_e_finite(v10188)) {r.issues=4u;return r;}
    precise float v10189 = 1.0 - v10188; // F11781
    if (!qcm_rare1a_e_finite(v10189)) {r.issues=4u;return r;}
    precise float v10190 = clamp(v10189,0.0,1.0); // F11782
    if (!qcm_rare1a_e_finite(v10190)) {r.issues=4u;return r;}
    precise float v10191 = 1.0 - v10190; // F11783
    if (!qcm_rare1a_e_finite(v10191)) {r.issues=4u;return r;}
    precise float v10192 = v5966 * 4.7037506103515625; // F11784
    if (!qcm_rare1a_e_finite(v10192)) {r.issues=4u;return r;}
    precise float v10193 = v10192 + 0.427946001291275; // F11785
    if (!qcm_rare1a_e_finite(v10193)) {r.issues=4u;return r;}
    precise float v10194 = v10191 * v10193; // F11786
    if (!qcm_rare1a_e_finite(v10194)) {r.issues=4u;return r;}
    precise float v10195 = dot(float3(v5394, v5395, v5396),float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023)); // F11787
    if (!qcm_rare1a_e_finite(v10195)) {r.issues=4u;return r;}
    precise float v10196 = v10194 + v10195; // F11788
    if (!qcm_rare1a_e_finite(v10196)) {r.issues=4u;return r;}
    precise float v10197 = clamp(v10196,0.0,1.0); // F11789
    if (!qcm_rare1a_e_finite(v10197)) {r.issues=4u;return r;}
    precise float v10198 = max(v10197,0.029999999329447746); // F11790
    if (!qcm_rare1a_e_finite(v10198)) {r.issues=4u;return r;}
    precise float v10199 = v10198 * v10198; // F11791
    if (!qcm_rare1a_e_finite(v10199)) {r.issues=4u;return r;}
    precise float v10200 = v10199 * v10199; // F11792
    if (!qcm_rare1a_e_finite(v10200)) {r.issues=4u;return r;}
    precise float v10201 = v10200 * -3.321929931640625; // F11793
    if (!qcm_rare1a_e_finite(v10201)) {r.issues=4u;return r;}
    precise float v10202 = exp2(v10201); // F11794
    if (!qcm_rare1a_e_finite(v10202)) {r.issues=4u;return r;}
    precise float v10203 = 1.0 - v10202; // F11795
    if (!qcm_rare1a_e_finite(v10203)) {r.issues=4u;return r;}

    precise float v10205 = v10203; // F11799 bit22-set phi, not the clear-arm 1
    precise float v7271 = u.diffuse7271.x;precise float v7272 = u.diffuse7271.y;precise float v7273 = u.diffuse7271.z;
    precise float v10206 = v10205 * v4015; // F11800
    if (!qcm_rare1a_e_finite(v10206)) {r.issues=4u;return r;}
    precise float v10207 = v10157 * v7271; // F11801
    if (!qcm_rare1a_e_finite(v10207)) {r.issues=4u;return r;}
    precise float v10208 = v10207 * v10206; // F11802
    if (!qcm_rare1a_e_finite(v10208)) {r.issues=4u;return r;}
    precise float v10209 = v10158 * v7272; // F11803
    if (!qcm_rare1a_e_finite(v10209)) {r.issues=4u;return r;}
    precise float v10210 = v10209 * v10206; // F11804
    if (!qcm_rare1a_e_finite(v10210)) {r.issues=4u;return r;}
    precise float v10211 = v10159 * v7273; // F11805
    if (!qcm_rare1a_e_finite(v10211)) {r.issues=4u;return r;}
    precise float v10212 = v10211 * v10206; // F11806
    if (!qcm_rare1a_e_finite(v10212)) {r.issues=4u;return r;}
    precise float v10213 = 1.0 - v10205; // F11807
    if (!qcm_rare1a_e_finite(v10213)) {r.issues=4u;return r;}

    precise float v10214 = 0.0;precise float v10215 = 0.0;precise float v10216 = 0.0; // F11808..11810 original bit22-set arms
    precise float v10217 = v10208;precise float v10218 = v10210;precise float v10219 = v10212; // F11811..11813
    precise float v10220 = v10213; // F11814
    precise float v10221 = v10214 + v10178; // F11815
    if (!qcm_rare1a_e_finite(v10221)) {r.issues=4u;return r;}
    precise float v10222 = v10215 + v10179; // F11816
    if (!qcm_rare1a_e_finite(v10222)) {r.issues=4u;return r;}
    precise float v10223 = v10216 + v10180; // F11817
    if (!qcm_rare1a_e_finite(v10223)) {r.issues=4u;return r;}
    precise float v10224 = v10217 + v10182; // F11818
    if (!qcm_rare1a_e_finite(v10224)) {r.issues=4u;return r;}
    precise float v10225 = v10218 + v10184; // F11819
    if (!qcm_rare1a_e_finite(v10225)) {r.issues=4u;return r;}
    precise float v10226 = v10219 + v10186; // F11820
    if (!qcm_rare1a_e_finite(v10226)) {r.issues=4u;return r;}

    // F11824..11834 chosen energy20-clear phi arms; bypass values are not fabricated.
    r.reflection10228=float3(v10224, v10225, v10226);r.diffuse10231=float3(v10221, v10222, v10223);
    r.transport.tx_energy_coverage=float3(v10157, v10158, v10159);
    r.transport.alpha_factor=v10220;r.transport.coverage=v4015;r.transport.issues=0u;r.transport.computed=1u;
    r.reciprocal_gain10238=v7332;r.computed=1u;return r;
}
// Source-callable finite material chain. No UI accepts NV/q/finished energy/lighting packets.
// Caller must produce same NV coarse derivatives uniformly before any varying return.
qcm_Rare1aMDistribution qcm_rare1a_m_evaluate(qcm_Rare1aMInstanceRaw i, qcm_Rare1aMDescriptorRaw d, qcm_Rare1aMSceneRaw s, qcm_Rare1aMUpstream u, qcm_Rare1aENv nv, float dx9968, float dy9969, qcm_Rare1aEGate quad_gate, qcm_Rare1aEnergy energy, qcm_Rare1aBeer tx5397, qcm_Rare1aCoverage coverage4015, uint4 raw_r8, qcm_Rare1aEGate raw_gate) {
    qcm_Rare1aMDistribution failed = (qcm_Rare1aMDistribution)0;
    failed.issues=u.issues|nv.issues|energy.issues|tx5397.issues|coverage4015.issues|qcm_rare1a_e_gate(raw_gate,2u);
    if (u.computed!=1u||nv.computed!=1u||energy.computed!=1u||tx5397.computed!=1u||coverage4015.computed!=1u) {failed.issues|=1u;}
    if (failed.issues!=0u) {return failed;}
    if ((raw_r8.z&1048576u)!=0u||(raw_r8.y&4194304u)==0u) {failed.issues=16u;return failed;}
    qcm_Rare1aMInstance inst = qcm_rare1a_m_instance(i,d,s,u);
    if (inst.computed!=1u||inst.issues!=0u) {failed.issues=inst.issues|1u;return failed;}
    qcm_Rare1aViewFresnel view = qcm_rare1a_e_view_fresnel(nv,dx9968,dy9969,inst.instance12,s.scene7.yz,quad_gate,i.gate);
    if (view.computed!=1u||view.issues!=0u) {failed.issues=view.issues|1u;return failed;}
    qcm_Rare1aMResponse response = qcm_rare1a_m_response(inst,s,u,nv,view);
    if (response.computed!=1u||response.issues!=0u) {failed.issues=response.issues|1u;return failed;}
    qcm_Rare1aAmount amount = qcm_rare1a_e_amount(view,energy,u.reflection7267,u.selected9856,u.sidecolour2830,u.amount_scale2839,u.amount5977,u.gate);
    if (amount.computed!=1u||amount.issues!=0u) {failed.issues=amount.issues|1u;return failed;}
    qcm_Rare1aMBasis basis = qcm_rare1a_m_basis(response,amount,u);
    if (basis.computed!=1u||basis.issues!=0u) {failed.issues=basis.issues|1u;return failed;}
    return qcm_rare1a_m_distribution(basis,response,amount,energy,u,nv,tx5397,coverage4015,raw_r8,raw_gate);
}

// Private bounded finite Own1a geometric roughness prelude. Source-only caller proposal.
// Actual coarse derivatives are supplied in the original X/absX/Y order by the caller;
// these private packets are not editable completion inputs or native quad readback.




// Own F7230..7232. G5974 is its true post-weather phi, not generic a.gloss.
qcm_Rare1aRSmoothness qcm_rare1a_r_smoothness(float g5974, qcm_Rare1aEGate material_gate) {
    qcm_Rare1aRSmoothness r = (qcm_Rare1aRSmoothness)0;r.issues=qcm_rare1a_e_gate(material_gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite(g5974)) {r.issues=4u;return r;}
    precise float v6013 = 1.0 - g5974; // F7230
    precise float v6014 = max(v6013,0.029999999329447746); // F7231
    precise float v6015 = v6014 * v6014; // F7232
    if (!qcm_rare1a_e_finite(v6013)||!qcm_rare1a_e_finite(v6014)||!qcm_rare1a_e_finite(v6015)) {r.issues=4u;return r;}
    r.value6015=v6015;r.computed=1u;return r;
}
// Own F592..595 and F7932..7937. Raw geometric normal and front sign are separate from mapped N5968.
qcm_Rare1aRNormal qcm_rare1a_r_normal(float3 raw116, bool front_facing, float camera9z, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate camera_gate) {
    qcm_Rare1aRNormal r = (qcm_Rare1aRNormal)0;r.issues=qcm_rare1a_e_gate(geometry_gate,1u)|qcm_rare1a_e_gate(camera_gate,1u);
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(raw116)||!qcm_rare1a_e_finite(camera9z)) {r.issues=4u;return r;}
    precise float v252 = select(front_facing, 1.0, -1.0); // F592
    precise float v253 = raw116.x * v252; // F593
    precise float v254 = raw116.y * v252; // F594
    precise float v255 = raw116.z * v252; // F595
    precise float v6666 = dot(float3(v253, v254, v255),float3(v253, v254, v255)); // F7932
    if (!qcm_rare1a_e_finite(v253)||!qcm_rare1a_e_finite(v254)||!qcm_rare1a_e_finite(v255)||!qcm_rare1a_e_finite(v6666)) {r.issues=4u;return r;}
    if (v6666<=0.0) {r.issues=8u;return r;}
    precise float v6667 = rsqrt(v6666); // F7933
    precise float v6668 = v6667 * v253; // F7934
    precise float v6669 = v6667 * v254; // F7935
    precise float v6670 = v6667 * v255; // F7936
    precise float v6671 = camera9z * 0.3535533845424652; // F7937
    if (!qcm_rare1a_e_finite(v6667)||!qcm_rare1a_e_finite(v6668)||!qcm_rare1a_e_finite(v6669)||!qcm_rare1a_e_finite(v6670)||!qcm_rare1a_e_finite(v6671)) {r.issues=4u;return r;}
    r.value=float3(v6668, v6669, v6670);r.scale6671=v6671;r.computed=1u;return r;
}
// Caller performs coarse X(x), X(y), X(z), then this abs-X stage before its coarse Y calls.
qcm_Rare1aRX qcm_rare1a_r_x(float3 dx6672, qcm_Rare1aEGate quad_gate) {
    qcm_Rare1aRX r = (qcm_Rare1aRX)0;r.issues=qcm_rare1a_e_gate(quad_gate,1u);if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(dx6672)) {r.issues=4u;return r;}
    precise float v6675 = abs(dx6672.x); // F7941
    precise float v6676 = abs(dx6672.y); // F7942
    precise float v6677 = abs(dx6672.z); // F7943
    r.abs_x=float3(v6675, v6676, v6677);r.computed=1u;return r;
}
// Own F7947..7973. dy6678 comes from coarse Y of the same actual normalized geometry packet.
qcm_Rare1aRoughness qcm_rare1a_r_finish(qcm_Rare1aRNormal base, qcm_Rare1aRX x, float3 dy6678, qcm_Rare1aRSmoothness smoothness, qcm_Rare1aEGate quad_gate) {
    qcm_Rare1aRoughness r = (qcm_Rare1aRoughness)0;r.issues=base.issues|x.issues|smoothness.issues|qcm_rare1a_e_gate(quad_gate,1u);
    if (base.computed!=1u||x.computed!=1u||smoothness.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}
    if (!qcm_rare1a_e_finite3(base.value)||!qcm_rare1a_e_finite(base.scale6671)||!qcm_rare1a_e_finite3(x.abs_x)
        ||!qcm_rare1a_e_finite3(dy6678)||!qcm_rare1a_e_finite(smoothness.value6015)) {r.issues=4u;return r;}
    precise float v6668 = base.value.x;precise float v6669 = base.value.y;precise float v6670 = base.value.z;precise float v6671 = base.scale6671;
    precise float v6675 = x.abs_x.x;precise float v6676 = x.abs_x.y;precise float v6677 = x.abs_x.z;precise float v6015 = smoothness.value6015;
    precise float v6681 = abs(dy6678.x); // F7947
    precise float v6682 = abs(dy6678.y); // F7948
    precise float v6683 = abs(dy6678.z); // F7949
    precise float v6684 = v6681 + v6675; // F7950
    precise float v6685 = v6682 + v6676; // F7951
    precise float v6686 = v6683 + v6677; // F7952
    precise float v6687 = v6684 * v6671; // F7953
    precise float v6688 = v6685 * v6671; // F7954
    precise float v6689 = v6686 * v6671; // F7955
    precise float v6690 = v6687 + v6668; // F7956
    precise float v6691 = v6688 + v6669; // F7957
    precise float v6692 = v6689 + v6670; // F7958
    precise float v6693 = dot(float3(v6690, v6691, v6692),float3(v6690, v6691, v6692)); // F7959
    if (!qcm_rare1a_e_finite(v6684)||!qcm_rare1a_e_finite(v6685)||!qcm_rare1a_e_finite(v6686)
        ||!qcm_rare1a_e_finite(v6687)||!qcm_rare1a_e_finite(v6688)||!qcm_rare1a_e_finite(v6689)
        ||!qcm_rare1a_e_finite(v6690)||!qcm_rare1a_e_finite(v6691)||!qcm_rare1a_e_finite(v6692)||!qcm_rare1a_e_finite(v6693)) {r.issues=4u;return r;}
    if (v6693<=0.0) {r.issues=8u;return r;}
    precise float v6694 = rsqrt(v6693); // F7960
    precise float v6695 = v6694 * v6690; // F7961
    precise float v6696 = v6691 * v6694; // F7962
    precise float v6697 = v6692 * v6694; // F7963
    precise float v6698 = dot(float3(v6695, v6696, v6697),float3(v6668, v6669, v6670)); // F7964
    precise float v6699 = v6698 + -1.0; // F7965
    precise float v6700 = v6015 * v6015; // F7966
    precise float v6701 = v6699 * 0.013571701943874359; // F7967
    precise float v6702 = v6700 - v6701; // F7968
    precise float v6703 = max(v6702,0.0); // F7969
    if (!qcm_rare1a_e_finite(v6694)||!qcm_rare1a_e_finite(v6695)||!qcm_rare1a_e_finite(v6696)||!qcm_rare1a_e_finite(v6697)
        ||!qcm_rare1a_e_finite(v6698)||!qcm_rare1a_e_finite(v6699)||!qcm_rare1a_e_finite(v6700)
        ||!qcm_rare1a_e_finite(v6701)||!qcm_rare1a_e_finite(v6702)||!qcm_rare1a_e_finite(v6703)) {r.issues=4u;return r;}
    if (v6703<=0.0) {r.issues=8u;return r;}
    precise float v6704 = log2(v6703); // F7970
    precise float v6705 = v6704 * 0.25; // F7971
    precise float v6706 = exp2(v6705); // F7972
    precise float v6707 = 1.0 - v6706; // F7973
    if (!qcm_rare1a_e_finite(v6704)||!qcm_rare1a_e_finite(v6705)||!qcm_rare1a_e_finite(v6706)||!qcm_rare1a_e_finite(v6707)) {r.issues=4u;return r;}
    r.inverse6706=v6706;r.value6707=v6707;r.computed=1u;return r;
}