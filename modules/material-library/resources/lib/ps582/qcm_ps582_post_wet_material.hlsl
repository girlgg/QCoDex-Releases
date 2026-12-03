// requires: qcm_ps582_own_emission
// Registered bounded own PS582 bounded post-wet material source-order preview leaves.
// Original DXBC 58220f56cb986849d7ffba03e345a5db5648056ca2cc01b269e54f20568b0f1e.
// Physical F-lines refer to text SHA38a1e21abfc6c2cc1438df9324ec0a917071f5e350badda67512423a143c807a.
// Requires unchanged177 qcm_ps582_e_* definitions. No bindings, shader entry, derivatives,
// textures, implicit defaults, registration, light loop, RT outputs or native-word claim.

struct qcm_ps582_post_Phi {
    qcm_ps582_e_Vec3 f0_4833;
    qcm_ps582_e_Vec3 cd_4836;
    qcm_ps582_e_Vec3 side_4839;
    qcm_ps582_e_Vec3 normal_4842;
    qcm_ps582_e_Scalar g_4845;
    qcm_ps582_e_Scalar scalar_4846;
    qcm_ps582_e_Scalar scalar_4847;
    // Distinct pre-global source carry; these are not scalar_4847 aliases.
    qcm_ps582_e_Scalar scalar_3547;
    qcm_ps582_e_Scalar scalar_3548;
    // Original phi4861, not raw FLAGS, alpha opacity or caller-selected enable bit.
    qcm_ps582_e_Scalar reach_4861;
    qcm_ps582_e_Gate same_source_scope;
};
qcm_ps582_post_Phi qcm_ps582_post_Phi_make(qcm_ps582_e_Vec3 f0_4833, qcm_ps582_e_Vec3 cd_4836, qcm_ps582_e_Vec3 side_4839, qcm_ps582_e_Vec3 normal_4842, qcm_ps582_e_Scalar g_4845, qcm_ps582_e_Scalar scalar_4846, qcm_ps582_e_Scalar scalar_4847, qcm_ps582_e_Scalar scalar_3547, qcm_ps582_e_Scalar scalar_3548, qcm_ps582_e_Scalar reach_4861, qcm_ps582_e_Gate same_source_scope) { qcm_ps582_post_Phi result_struct = {f0_4833, cd_4836, side_4839, normal_4842, g_4845, scalar_4846, scalar_4847, scalar_3547, scalar_3548, reach_4861, same_source_scope}; return result_struct; }
struct qcm_ps582_post_Rain {
    // All come from this fragment's executed4863..5275 prelude, or explicit authored
    // original-semantic endpoints. Endpoint origin2 requires independent provenance.
    qcm_ps582_e_Scalar original_view_dot_4864;
    qcm_ps582_e_Scalar one_minus_mask_4865;
    qcm_ps582_e_Scalar s_cubic_complement_4878;
    qcm_ps582_e_Scalar amount_4907;
    qcm_ps582_e_Scalar distance_fade_4931;
    qcm_ps582_e_Scalar mask_max_4933;
    qcm_ps582_e_Vec3 normal_5272;
    qcm_ps582_e_Scalar weight_5275;
    // Original3729 is distinct from reach4861 and max4933.
    qcm_ps582_e_Scalar original_mask_3729;
    qcm_ps582_e_Gate same_source_scope;
};
qcm_ps582_post_Rain qcm_ps582_post_Rain_make(qcm_ps582_e_Scalar original_view_dot_4864, qcm_ps582_e_Scalar one_minus_mask_4865, qcm_ps582_e_Scalar s_cubic_complement_4878, qcm_ps582_e_Scalar amount_4907, qcm_ps582_e_Scalar distance_fade_4931, qcm_ps582_e_Scalar mask_max_4933, qcm_ps582_e_Vec3 normal_5272, qcm_ps582_e_Scalar weight_5275, qcm_ps582_e_Scalar original_mask_3729, qcm_ps582_e_Gate same_source_scope) { qcm_ps582_post_Rain result_struct = {original_view_dot_4864, one_minus_mask_4865, s_cubic_complement_4878, amount_4907, distance_fade_4931, mask_max_4933, normal_5272, weight_5275, original_mask_3729, same_source_scope}; return result_struct; }
struct qcm_ps582_post_Result {
    uint issues; uint computed;
    float3 f0_5410; float3 cd_5413; float3 side_4839;
    float3 normal_5416; float g_5419;
    float scalar_5420; float scalar_5421; float scalar_5422; float scalar_5423;
    uint rain_executed; uint material_mix_executed;
};
struct qcm_ps582_post_ScalarResult { uint issues; uint computed; float value; };
struct qcm_ps582_post_SideIteration {
    uint issues; uint computed; float3 side_4801; float scalar_4805;
};
struct qcm_ps582_post_NormalResult {
    uint issues; uint computed; float3 normalized_6113;
};
struct qcm_ps582_post_FilterResult {
    uint issues; uint computed; float g_6152; float log_argument_6148;
};
uint qcm_ps582_post_scalar_issues(qcm_ps582_e_Scalar x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_post_vec3_issues(qcm_ps582_e_Vec3 x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite3(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
// sub nsw2129859010 - w is defined precisely for w >= -17624637.
// No unsigned wrapping, floating reciprocal or clamp replaces the source word operation.
uint qcm_ps582_post_sub_issues(int w) {
    if ((w < -17624637)) { return qcm_ps582_e_DOMAIN; }
    return 0u;
}

qcm_ps582_post_Result qcm_ps582_post_material(
    qcm_ps582_e_Profile profile,
    qcm_ps582_post_Phi x,
    qcm_ps582_post_Rain rain) {
    qcm_ps582_post_Result r = (qcm_ps582_post_Result)0;
    if ((profile.computed != 1u || profile.issues != 0u)) {
        r.issues = profile.issues | qcm_ps582_e_UPSTREAM; return r;
    }
    r.issues = qcm_ps582_e_gate(x.same_source_scope)
        | qcm_ps582_post_vec3_issues(x.f0_4833) | qcm_ps582_post_vec3_issues(x.cd_4836)
        | qcm_ps582_post_vec3_issues(x.side_4839) | qcm_ps582_post_vec3_issues(x.normal_4842)
        | qcm_ps582_post_scalar_issues(x.g_4845) | qcm_ps582_post_scalar_issues(x.scalar_4846)
        | qcm_ps582_post_scalar_issues(x.scalar_4847) | qcm_ps582_post_scalar_issues(x.scalar_3547)
        | qcm_ps582_post_scalar_issues(x.scalar_3548) | qcm_ps582_post_scalar_issues(x.reach_4861);
    if ((r.issues != 0u)) { return r; }
    // Phi defaults represent the actual4832->5409 predecessor, not a failed-input fallback.
    r.f0_5410 = x.f0_4833.value;
    r.cd_5413 = x.cd_4836.value;
    r.side_4839 = x.side_4839.value;
    r.normal_5416 = x.normal_4842.value;
    r.g_5419 = x.g_4845.value;
    r.scalar_5420 = x.scalar_4846.value;
    r.scalar_5421 = x.scalar_3547.value;
    r.scalar_5422 = x.scalar_3548.value;
    r.scalar_5423 = x.scalar_4847.value;
    // F5903 original finite-domain UNE: rain branch only when phi4861 != 0.
    if ((x.reach_4861.value == 0.0)) { r.computed = 1u; return r; }
    r.rain_executed = 1u;
    r.issues = qcm_ps582_e_gate(rain.same_source_scope)
        | qcm_ps582_post_scalar_issues(rain.original_view_dot_4864)
        | qcm_ps582_post_scalar_issues(rain.one_minus_mask_4865)
        | qcm_ps582_post_scalar_issues(rain.s_cubic_complement_4878)
        | qcm_ps582_post_scalar_issues(rain.amount_4907)
        | qcm_ps582_post_scalar_issues(rain.distance_fade_4931)
        | qcm_ps582_post_scalar_issues(rain.mask_max_4933)
        | qcm_ps582_post_vec3_issues(rain.normal_5272)
        | qcm_ps582_post_scalar_issues(rain.weight_5275)
        | qcm_ps582_post_scalar_issues(rain.original_mask_3729);
    if ((r.issues != 0u)) { return r; }
    // Original max4933 and max5270/literal0 guarantee these two nonnegative values.
    // This is a source-domain check, not a clamp or a zero default.
    if ((rain.mask_max_4933.value < 0.0 || rain.weight_5275.value < 0.0)) {
        r.issues = qcm_ps582_e_DOMAIN; return r;
    }
    precise float v4833 = x.f0_4833.value.x; precise float v4834 = x.f0_4833.value.y; precise float v4835 = x.f0_4833.value.z;
    precise float v4836 = x.cd_4836.value.x; precise float v4837 = x.cd_4836.value.y; precise float v4838 = x.cd_4836.value.z;
    precise float v4842 = x.normal_4842.value.x; precise float v4843 = x.normal_4842.value.y; precise float v4844 = x.normal_4842.value.z;
    precise float v4845 = x.g_4845.value; precise float v4846 = x.scalar_4846.value; precise float v4847 = x.scalar_4847.value;
    precise float v3547 = x.scalar_3547.value; precise float v3548 = x.scalar_3548.value;
    precise float v4864 = rain.original_view_dot_4864.value; precise float v4865 = rain.one_minus_mask_4865.value;
    precise float v4878 = rain.s_cubic_complement_4878.value; precise float v4907 = rain.amount_4907.value;
    precise float v4931 = rain.distance_fade_4931.value; precise float v4933 = rain.mask_max_4933.value;
    precise float v5272 = rain.normal_5272.value.x; precise float v5273 = rain.normal_5272.value.y; precise float v5274 = rain.normal_5272.value.z;
    precise float v5275 = rain.weight_5275.value; precise float v3729 = rain.original_mask_3729.value;
    precise float v5276 = v5275 * asfloat(0x42a9ffffu); // %5276, F6388
    if ((!qcm_ps582_e_finite(v5276))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5277 = v5276 + asfloat(0xbeaaaaaau); // %5277, F6389
    if ((!qcm_ps582_e_finite(v5277))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5278 = clamp(v5277, 0.0, 1.0); // %5278, F6390
    if ((!qcm_ps582_e_finite(v5278))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5279 = max(v4933, v5278); // %5279, F6391
    if ((!qcm_ps582_e_finite(v5279))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5280 = v4836 * asfloat(0x3f515c31u); // %5280, F6392
    if ((!qcm_ps582_e_finite(v5280))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5281 = v4837 * asfloat(0x3f515c31u); // %5281, F6393
    if ((!qcm_ps582_e_finite(v5281))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5282 = v4838 * asfloat(0x3f515c31u); // %5282, F6394
    if ((!qcm_ps582_e_finite(v5282))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5283 = v5280 + asfloat(0x3e40efddu); // %5283, F6395
    if ((!qcm_ps582_e_finite(v5283))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5284 = v5283 * v4836; // %5284, F6396
    if ((!qcm_ps582_e_finite(v5284))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5285 = v5284 + asfloat(0x3c887301u); // %5285, F6397
    if ((!qcm_ps582_e_finite(v5285))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5286 = v5281 + asfloat(0x3e40efddu); // %5286, F6398
    if ((!qcm_ps582_e_finite(v5286))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5287 = v5286 * v4837; // %5287, F6399
    if ((!qcm_ps582_e_finite(v5287))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5288 = v5287 + asfloat(0x3c887301u); // %5288, F6400
    if ((!qcm_ps582_e_finite(v5288))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5289 = v5282 + asfloat(0x3e40efddu); // %5289, F6401
    if ((!qcm_ps582_e_finite(v5289))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5290 = v5289 * v4838; // %5290, F6402
    if ((!qcm_ps582_e_finite(v5290))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5291 = v5290 + asfloat(0x3c887301u); // %5291, F6403
    if ((!qcm_ps582_e_finite(v5291))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5292 = clamp(v5285, 0.0, 1.0); // %5292, F6404
    if ((!qcm_ps582_e_finite(v5292))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5293 = clamp(v5288, 0.0, 1.0); // %5293, F6405
    if ((!qcm_ps582_e_finite(v5293))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5294 = clamp(v5291, 0.0, 1.0); // %5294, F6406
    if ((!qcm_ps582_e_finite(v5294))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5295 = v5292 - v4836; // %5295, F6407
    if ((!qcm_ps582_e_finite(v5295))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5296 = v5293 - v4837; // %5296, F6408
    if ((!qcm_ps582_e_finite(v5296))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5297 = v5294 - v4838; // %5297, F6409
    if ((!qcm_ps582_e_finite(v5297))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5298 = v5279 * v4907; // %5298, F6410
    if ((!qcm_ps582_e_finite(v5298))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5299 = v5295 * v5298; // %5299, F6411
    if ((!qcm_ps582_e_finite(v5299))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5300 = v5296 * v5298; // %5300, F6412
    if ((!qcm_ps582_e_finite(v5300))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5301 = v5297 * v5298; // %5301, F6413
    if ((!qcm_ps582_e_finite(v5301))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5302 = v5299 + v4836; // %5302, F6414
    if ((!qcm_ps582_e_finite(v5302))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5303 = v5300 + v4837; // %5303, F6415
    if ((!qcm_ps582_e_finite(v5303))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5304 = v5301 + v4838; // %5304, F6416
    if ((!qcm_ps582_e_finite(v5304))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    bool v5305 = v4931 == 0.0; // %5305, F6417
    bool v5306 = v3729 == 1.0; // %5306, F6418
    bool v5307 = v5306 || v5305; // %5307, F6419
    r.cd_5413 = float3(v5302, v5303, v5304);
    // Cd is already updated on BOTH active predecessors. No weight-zero shortcut.
    if ((v5307)) { r.computed = 1u; return r; }
    r.material_mix_executed = 1u;
    precise float v5309 = clamp(v5279, 0.0, 1.0); // %5309, F6423
    if ((!qcm_ps582_e_finite(v5309))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5310 = asint(v4833); // %5310, F6424
    int v5311 = v5310 >> 1u; // %5311, F6425
    int v5312 = v5311 + 532487669; // %5312, F6426
    precise float v5313 = asfloat(v5312); // %5313, F6427
    if ((!qcm_ps582_e_finite(v5313))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5314 = 1.0 - v5313; // %5314, F6428
    if ((!qcm_ps582_e_finite(v5314))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5315 = asint(v5314); // %5315, F6429
    r.issues = qcm_ps582_post_sub_issues(v5315);
    if ((r.issues != 0u)) { return r; }
    int v5316 = 2129859010 - v5315; // %5316, F6430
    precise float v5317 = asfloat(v5316); // %5317, F6431
    if ((!qcm_ps582_e_finite(v5317))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5318 = v5317 * 2.0; // %5318, F6432
    if ((!qcm_ps582_e_finite(v5318))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5319 = asint(v4834); // %5319, F6433
    int v5320 = v5319 >> 1u; // %5320, F6434
    int v5321 = v5320 + 532487669; // %5321, F6435
    precise float v5322 = asfloat(v5321); // %5322, F6436
    if ((!qcm_ps582_e_finite(v5322))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5323 = 1.0 - v5322; // %5323, F6437
    if ((!qcm_ps582_e_finite(v5323))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5324 = asint(v5323); // %5324, F6438
    r.issues = qcm_ps582_post_sub_issues(v5324);
    if ((r.issues != 0u)) { return r; }
    int v5325 = 2129859010 - v5324; // %5325, F6439
    precise float v5326 = asfloat(v5325); // %5326, F6440
    if ((!qcm_ps582_e_finite(v5326))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5327 = v5326 * 2.0; // %5327, F6441
    if ((!qcm_ps582_e_finite(v5327))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5328 = asint(v4835); // %5328, F6442
    int v5329 = v5328 >> 1u; // %5329, F6443
    int v5330 = v5329 + 532487669; // %5330, F6444
    precise float v5331 = asfloat(v5330); // %5331, F6445
    if ((!qcm_ps582_e_finite(v5331))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5332 = 1.0 - v5331; // %5332, F6446
    if ((!qcm_ps582_e_finite(v5332))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5333 = asint(v5332); // %5333, F6447
    r.issues = qcm_ps582_post_sub_issues(v5333);
    if ((r.issues != 0u)) { return r; }
    int v5334 = 2129859010 - v5333; // %5334, F6448
    precise float v5335 = asfloat(v5334); // %5335, F6449
    if ((!qcm_ps582_e_finite(v5335))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5336 = v5335 * 2.0; // %5336, F6450
    if ((!qcm_ps582_e_finite(v5336))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5337 = asfloat(0x40154fdfu) - v5318; // %5337, F6451
    if ((!qcm_ps582_e_finite(v5337))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5338 = v5318 + asfloat(0x3eaa7ef8u); // %5338, F6452
    if ((!qcm_ps582_e_finite(v5338))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5339 = asint(v5338); // %5339, F6453
    r.issues = qcm_ps582_post_sub_issues(v5339);
    if ((r.issues != 0u)) { return r; }
    int v5340 = 2129859010 - v5339; // %5340, F6454
    precise float v5341 = asfloat(v5340); // %5341, F6455
    if ((!qcm_ps582_e_finite(v5341))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5342 = v5341 * v5337; // %5342, F6456
    if ((!qcm_ps582_e_finite(v5342))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5343 = v5342 * v5342; // %5343, F6457
    if ((!qcm_ps582_e_finite(v5343))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5344 = asfloat(0x40154fdfu) - v5327; // %5344, F6458
    if ((!qcm_ps582_e_finite(v5344))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5345 = v5327 + asfloat(0x3eaa7ef8u); // %5345, F6459
    if ((!qcm_ps582_e_finite(v5345))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5346 = asint(v5345); // %5346, F6460
    r.issues = qcm_ps582_post_sub_issues(v5346);
    if ((r.issues != 0u)) { return r; }
    int v5347 = 2129859010 - v5346; // %5347, F6461
    precise float v5348 = asfloat(v5347); // %5348, F6462
    if ((!qcm_ps582_e_finite(v5348))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5349 = v5348 * v5344; // %5349, F6463
    if ((!qcm_ps582_e_finite(v5349))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5350 = v5349 * v5349; // %5350, F6464
    if ((!qcm_ps582_e_finite(v5350))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5351 = asfloat(0x40154fdfu) - v5336; // %5351, F6465
    if ((!qcm_ps582_e_finite(v5351))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5352 = v5336 + asfloat(0x3eaa7ef8u); // %5352, F6466
    if ((!qcm_ps582_e_finite(v5352))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int v5353 = asint(v5352); // %5353, F6467
    r.issues = qcm_ps582_post_sub_issues(v5353);
    if ((r.issues != 0u)) { return r; }
    int v5354 = 2129859010 - v5353; // %5354, F6468
    precise float v5355 = asfloat(v5354); // %5355, F6469
    if ((!qcm_ps582_e_finite(v5355))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5356 = v5355 * v5351; // %5356, F6470
    if ((!qcm_ps582_e_finite(v5356))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5357 = v5356 * v5356; // %5357, F6471
    if ((!qcm_ps582_e_finite(v5357))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5358 = max(asfloat(0x3ccccccdu), v5343); // %5358, F6472
    if ((!qcm_ps582_e_finite(v5358))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5359 = max(asfloat(0x3ccccccdu), v5350); // %5359, F6473
    if ((!qcm_ps582_e_finite(v5359))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5360 = max(asfloat(0x3ccccccdu), v5357); // %5360, F6474
    if ((!qcm_ps582_e_finite(v5360))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5361 = 1.0 - v4864; // %5361, F6475
    if ((!qcm_ps582_e_finite(v5361))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5362 = v5361 + v4878; // %5362, F6476
    if ((!qcm_ps582_e_finite(v5362))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5363 = clamp(v5362, 0.0, 1.0); // %5363, F6477
    if ((!qcm_ps582_e_finite(v5363))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5364 = v4865 * -0.5; // %5364, F6478
    if ((!qcm_ps582_e_finite(v5364))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5365 = v5364 * v4907; // %5365, F6479
    if ((!qcm_ps582_e_finite(v5365))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5366 = v5365 * v4931; // %5366, F6480
    if ((!qcm_ps582_e_finite(v5366))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5367 = v5366 * v5309; // %5367, F6481
    if ((!qcm_ps582_e_finite(v5367))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5368 = v5367 + 1.0; // %5368, F6482
    if ((!qcm_ps582_e_finite(v5368))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5369 = v4845 + -1.0; // %5369, F6483
    if ((!qcm_ps582_e_finite(v5369))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5370 = v5368 * v5369; // %5370, F6484
    if ((!qcm_ps582_e_finite(v5370))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5371 = v5370 + 1.0; // %5371, F6485
    if ((!qcm_ps582_e_finite(v5371))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5372 = v5358 - v4833; // %5372, F6486
    if ((!qcm_ps582_e_finite(v5372))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5373 = v5359 - v4834; // %5373, F6487
    if ((!qcm_ps582_e_finite(v5373))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5374 = v5360 - v4835; // %5374, F6488
    if ((!qcm_ps582_e_finite(v5374))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5375 = v5372 * v5275; // %5375, F6489
    if ((!qcm_ps582_e_finite(v5375))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5376 = v5373 * v5275; // %5376, F6490
    if ((!qcm_ps582_e_finite(v5376))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5377 = v5374 * v5275; // %5377, F6491
    if ((!qcm_ps582_e_finite(v5377))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5378 = v5375 + v4833; // %5378, F6492
    if ((!qcm_ps582_e_finite(v5378))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5379 = v5376 + v4834; // %5379, F6493
    if ((!qcm_ps582_e_finite(v5379))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5380 = v5377 + v4835; // %5380, F6494
    if ((!qcm_ps582_e_finite(v5380))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5381 = v5272 - v4842; // %5381, F6495
    if ((!qcm_ps582_e_finite(v5381))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5382 = v5273 - v4843; // %5382, F6496
    if ((!qcm_ps582_e_finite(v5382))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5383 = v5274 - v4844; // %5383, F6497
    if ((!qcm_ps582_e_finite(v5383))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5384 = v5275 * v5381; // %5384, F6498
    if ((!qcm_ps582_e_finite(v5384))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5385 = v5275 * v5382; // %5385, F6499
    if ((!qcm_ps582_e_finite(v5385))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5386 = v5275 * v5383; // %5386, F6500
    if ((!qcm_ps582_e_finite(v5386))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5387 = v5384 + v4842; // %5387, F6501
    if ((!qcm_ps582_e_finite(v5387))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5388 = v5385 + v4843; // %5388, F6502
    if ((!qcm_ps582_e_finite(v5388))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5389 = v5386 + v4844; // %5389, F6503
    if ((!qcm_ps582_e_finite(v5389))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5390 = v5363 * v5275; // %5390, F6504
    if ((!qcm_ps582_e_finite(v5390))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5391 = clamp(v5371, 0.0, 1.0); // %5391, F6505
    if ((!qcm_ps582_e_finite(v5391))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5392 = 1.0 - v5391; // %5392, F6506
    if ((!qcm_ps582_e_finite(v5392))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5393 = v5390 * v5392; // %5393, F6507
    if ((!qcm_ps582_e_finite(v5393))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5394 = v5393 + v5391; // %5394, F6508
    if ((!qcm_ps582_e_finite(v5394))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5395 = 1.0 - v4846; // %5395, F6509
    if ((!qcm_ps582_e_finite(v5395))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5396 = v5275 * v5395; // %5396, F6510
    if ((!qcm_ps582_e_finite(v5396))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5397 = v5396 + v4846; // %5397, F6511
    if ((!qcm_ps582_e_finite(v5397))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5398 = v5275 * v3547; // %5398, F6512
    if ((!qcm_ps582_e_finite(v5398))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5399 = v3547 - v5398; // %5399, F6513
    if ((!qcm_ps582_e_finite(v5399))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5400 = v5275 * v3548; // %5400, F6514
    if ((!qcm_ps582_e_finite(v5400))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5401 = v3548 - v5400; // %5401, F6515
    if ((!qcm_ps582_e_finite(v5401))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5402 = v5275 * v4847; // %5402, F6516
    if ((!qcm_ps582_e_finite(v5402))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5403 = v4847 - v5402; // %5403, F6517
    if ((!qcm_ps582_e_finite(v5403))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5404 = dot(float3(v5387, v5388, v5389), float3(v5387, v5388, v5389)); // %5404, F6518
    if ((!qcm_ps582_e_finite(v5404))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v5404 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5405 = rsqrt(v5404); // %5405, F6519
    if ((!qcm_ps582_e_finite(v5405))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5406 = v5405 * v5387; // %5406, F6520
    if ((!qcm_ps582_e_finite(v5406))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5407 = v5405 * v5388; // %5407, F6521
    if ((!qcm_ps582_e_finite(v5407))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5408 = v5405 * v5389; // %5408, F6522
    if ((!qcm_ps582_e_finite(v5408))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.f0_5410 = float3(v5378, v5379, v5380);
    r.normal_5416 = float3(v5406, v5407, v5408);
    r.g_5419 = v5394;
    r.scalar_5420 = v5397;
    r.scalar_5421 = v5399;
    r.scalar_5422 = v5401;
    r.scalar_5423 = v5403;
    r.computed = 1u;
    return r;
}

// Original5458..5460 executes before the light-directed5461..6108 branch.
qcm_ps582_post_ScalarResult qcm_ps582_post_roughness_square(
    qcm_ps582_post_Result material) {
    qcm_ps582_post_ScalarResult r = (qcm_ps582_post_ScalarResult)0;
    if ((material.computed != 1u || material.issues != 0u)) {
        r.issues = material.issues | qcm_ps582_e_UPSTREAM; return r;
    }
    if ((!qcm_ps582_e_finite(material.g_5419))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5419 = material.g_5419;
    precise float v5458 = 1.0 - v5419; // %5458, F6578
    if ((!qcm_ps582_e_finite(v5458))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5459 = max(v5458, asfloat(0x3cf5c28fu)); // %5459, F6579
    if ((!qcm_ps582_e_finite(v5459))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5460 = v5459 * v5459; // %5460, F6580
    if ((!qcm_ps582_e_finite(v5460))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.value = v5460; r.computed = 1u; return r;
}

// Original204..206 is independent of late material normal5416..5418.
// Caller obtains the derivatives of THIS successful normalized result, not ddx(N5416).
qcm_ps582_post_NormalResult qcm_ps582_post_original_normal(
    qcm_ps582_e_Vec3 original_204,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_post_NormalResult r = (qcm_ps582_post_NormalResult)0;
    r.issues = qcm_ps582_e_gate(same_source_scope) | qcm_ps582_post_vec3_issues(original_204);
    if ((r.issues != 0u)) { return r; }
    precise float v204 = original_204.value.x; precise float v205 = original_204.value.y; precise float v206 = original_204.value.z;
    precise float v6111 = dot(float3(v204, v205, v206), float3(v204, v205, v206)); // %6111, F7280
    if ((!qcm_ps582_e_finite(v6111))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v6111 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v6112 = rsqrt(v6111); // %6112, F7281
    if ((!qcm_ps582_e_finite(v6112))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6113 = v6112 * v204; // %6113, F7282
    if ((!qcm_ps582_e_finite(v6113))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6114 = v6112 * v205; // %6114, F7283
    if ((!qcm_ps582_e_finite(v6114))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6115 = v6112 * v206; // %6115, F7284
    if ((!qcm_ps582_e_finite(v6115))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.normalized_6113 = float3(v6113, v6114, v6115);
    r.computed = 1u; return r;
}

qcm_ps582_post_FilterResult qcm_ps582_post_filter_g(
    qcm_ps582_post_ScalarResult roughness,
    qcm_ps582_post_NormalResult normal,
    qcm_ps582_e_Scalar camera9_z,
    qcm_ps582_e_Vec3 coarse_dx_6117,
    qcm_ps582_e_Vec3 coarse_dy_6123,
    qcm_ps582_e_Gate same_source_quad) {
    qcm_ps582_post_FilterResult r = (qcm_ps582_post_FilterResult)0;
    if ((roughness.computed != 1u || roughness.issues != 0u || normal.computed != 1u || normal.issues != 0u)) {
        r.issues = roughness.issues | normal.issues | qcm_ps582_e_UPSTREAM; return r;
    }
    r.issues = qcm_ps582_e_gate(same_source_quad) | qcm_ps582_post_scalar_issues(camera9_z)
        | qcm_ps582_post_vec3_issues(coarse_dx_6117) | qcm_ps582_post_vec3_issues(coarse_dy_6123);
    if ((!qcm_ps582_e_finite(roughness.value) || !qcm_ps582_e_finite3(normal.normalized_6113))) {
        r.issues = r.issues | qcm_ps582_e_NONFINITE;
    }
    if ((r.issues != 0u)) { return r; }
    precise float v5460 = roughness.value; precise float v5427 = camera9_z.value;
    precise float v6113 = normal.normalized_6113.x; precise float v6114 = normal.normalized_6113.y; precise float v6115 = normal.normalized_6113.z;
    precise float v6116 = v5427 * asfloat(0x3eb504f3u); // %6116, F7285
    if ((!qcm_ps582_e_finite(v6116))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Derivative endpoints6120..6128 require actual coarse derivatives of6113..6115.
    precise float v6117 = coarse_dx_6117.value.x; precise float v6118 = coarse_dx_6117.value.y; precise float v6119 = coarse_dx_6117.value.z;
    precise float v6120 = abs(v6117); // %6120, F7289
    if ((!qcm_ps582_e_finite(v6120))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6121 = abs(v6118); // %6121, F7290
    if ((!qcm_ps582_e_finite(v6121))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6122 = abs(v6119); // %6122, F7291
    if ((!qcm_ps582_e_finite(v6122))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6123 = coarse_dy_6123.value.x; precise float v6124 = coarse_dy_6123.value.y; precise float v6125 = coarse_dy_6123.value.z;
    precise float v6126 = abs(v6123); // %6126, F7295
    if ((!qcm_ps582_e_finite(v6126))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6127 = abs(v6124); // %6127, F7296
    if ((!qcm_ps582_e_finite(v6127))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6128 = abs(v6125); // %6128, F7297
    if ((!qcm_ps582_e_finite(v6128))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6129 = v6126 + v6120; // %6129, F7298
    if ((!qcm_ps582_e_finite(v6129))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6130 = v6127 + v6121; // %6130, F7299
    if ((!qcm_ps582_e_finite(v6130))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6131 = v6128 + v6122; // %6131, F7300
    if ((!qcm_ps582_e_finite(v6131))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6132 = v6129 * v6116; // %6132, F7301
    if ((!qcm_ps582_e_finite(v6132))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6133 = v6130 * v6116; // %6133, F7302
    if ((!qcm_ps582_e_finite(v6133))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6134 = v6131 * v6116; // %6134, F7303
    if ((!qcm_ps582_e_finite(v6134))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6135 = v6132 + v6113; // %6135, F7304
    if ((!qcm_ps582_e_finite(v6135))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6136 = v6133 + v6114; // %6136, F7305
    if ((!qcm_ps582_e_finite(v6136))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6137 = v6134 + v6115; // %6137, F7306
    if ((!qcm_ps582_e_finite(v6137))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6138 = dot(float3(v6135, v6136, v6137), float3(v6135, v6136, v6137)); // %6138, F7307
    if ((!qcm_ps582_e_finite(v6138))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v6138 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v6139 = rsqrt(v6138); // %6139, F7308
    if ((!qcm_ps582_e_finite(v6139))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6140 = v6139 * v6135; // %6140, F7309
    if ((!qcm_ps582_e_finite(v6140))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6141 = v6136 * v6139; // %6141, F7310
    if ((!qcm_ps582_e_finite(v6141))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6142 = v6137 * v6139; // %6142, F7311
    if ((!qcm_ps582_e_finite(v6142))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6143 = dot(float3(v6140, v6141, v6142), float3(v6113, v6114, v6115)); // %6143, F7312
    if ((!qcm_ps582_e_finite(v6143))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6144 = v6143 + -1.0; // %6144, F7313
    if ((!qcm_ps582_e_finite(v6144))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6145 = v5460 * v5460; // %6145, F7314
    if ((!qcm_ps582_e_finite(v6145))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6146 = v6144 * asfloat(0x3c5e5bd8u); // %6146, F7315
    if ((!qcm_ps582_e_finite(v6146))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6147 = v6145 - v6146; // %6147, F7316
    if ((!qcm_ps582_e_finite(v6147))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6148 = max(v6147, 0.0); // %6148, F7317
    if ((!qcm_ps582_e_finite(v6148))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Original unconditional log/exp. x=0 is outside this finite reference domain,
    // even if a caller considers G neutral. No epsilon, clamp replacement or fallback.
    if ((v6148 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v6149 = log2(v6148); // %6149, F7318
    if ((!qcm_ps582_e_finite(v6149))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6150 = v6149 * 0.25; // %6150, F7319
    if ((!qcm_ps582_e_finite(v6150))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6151 = exp2(v6150); // %6151, F7320
    if ((!qcm_ps582_e_finite(v6151))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v6152 = 1.0 - v6151; // %6152, F7321
    if ((!qcm_ps582_e_finite(v6152))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.g_6152 = v6152; r.log_argument_6148 = v6148;
    r.computed = 1u; return r;
}

// One already-selected global/decal iteration only. Does not decide/remap descriptors,
// sample resources, truncate the source mask loop, or claim the finalSide4839 producer.
qcm_ps582_post_SideIteration qcm_ps582_post_side_iteration(
    qcm_ps582_e_Vec3 previous_3994,
    qcm_ps582_e_Vec3 selected_side_4792,
    qcm_ps582_e_Scalar weight_4531,
    qcm_ps582_e_Scalar scalar_3997,
    qcm_ps582_e_Gate same_iteration_scope) {
    qcm_ps582_post_SideIteration r = (qcm_ps582_post_SideIteration)0;
    r.issues = qcm_ps582_e_gate(same_iteration_scope)
        | qcm_ps582_post_vec3_issues(previous_3994) | qcm_ps582_post_vec3_issues(selected_side_4792)
        | qcm_ps582_post_scalar_issues(weight_4531) | qcm_ps582_post_scalar_issues(scalar_3997);
    if ((r.issues != 0u)) { return r; }
    precise float v3994 = previous_3994.value.x; precise float v3995 = previous_3994.value.y; precise float v3996 = previous_3994.value.z;
    precise float v4792 = selected_side_4792.value.x; precise float v4793 = selected_side_4792.value.y; precise float v4794 = selected_side_4792.value.z;
    precise float v4531 = weight_4531.value; precise float v3997 = scalar_3997.value;
    precise float v4795 = v4792 - v3994; // %4795, F5828
    if ((!qcm_ps582_e_finite(v4795))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4796 = v4793 - v3995; // %4796, F5829
    if ((!qcm_ps582_e_finite(v4796))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4797 = v4794 - v3996; // %4797, F5830
    if ((!qcm_ps582_e_finite(v4797))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4798 = v4795 * v4531; // %4798, F5831
    if ((!qcm_ps582_e_finite(v4798))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4799 = v4796 * v4531; // %4799, F5832
    if ((!qcm_ps582_e_finite(v4799))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4800 = v4797 * v4531; // %4800, F5833
    if ((!qcm_ps582_e_finite(v4800))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4801 = v4798 + v3994; // %4801, F5834
    if ((!qcm_ps582_e_finite(v4801))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4802 = v4799 + v3995; // %4802, F5835
    if ((!qcm_ps582_e_finite(v4802))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4803 = v4800 + v3996; // %4803, F5836
    if ((!qcm_ps582_e_finite(v4803))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4804 = v3997 - v4531; // %4804, F5837
    if ((!qcm_ps582_e_finite(v4804))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v4805 = clamp(v4804, 0.0, 1.0); // %4805, F5838
    if ((!qcm_ps582_e_finite(v4805))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.side_4801 = float3(v4801, v4802, v4803); r.scalar_4805 = v4805;
    r.computed = 1u; return r;
}
