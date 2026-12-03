// requires: qcm_mask
// Native deb7 mask contract. Depends on qcm_mask.wgsl.
// Original PS deb7a80f046cdc045c6d8380e6389f009f6f0cac2033e11260a1ebd763f03794.
// Original preVS 79934a620c03c11b2262f6a5dc9d3474b4d83b8cc30fac021113df9793fb8e38.
// The full original ace2->deb7 text map is frozen with this candidate; it changes
// only nine materialRecord addresses by +32 and two debug hash tokens.
// This proves shared mask arithmetic only, not color2e3c or VS equivalence.
// Source mapping qualifies these mask operations; native GPU equivalence remains unverified.
// Caller qualifies complete GameIdentity and native shader/record contracts,
// record380/one-layer/first172/stride208, own deb7/79934 identities and actual views.
// Explicit authored semantic endpoints may be provided, but are never native evidence.
// COLOR Absent does not prove native locator0. Existing result helper remains scalar1-only.
// Every downstream consumer must require valid && issues==0; failure payload is uncomputed.

struct qcm_mask_Deb7ProfileInputs {
    qcm_mask_BoolInput exact_deb7_hair_identity;
    qcm_mask_BoolInput original_center_interpolation;
    qcm_mask_BoolInput neutral_dynamic_fade;
    qcm_mask_WordsInput r8;
    qcm_mask_WordsInput r85;
    qcm_mask_WordsInput r86;
    qcm_mask_WordsInput r89;
};
qcm_mask_Deb7ProfileInputs qcm_mask_Deb7ProfileInputs_make(qcm_mask_BoolInput exact_deb7_hair_identity, qcm_mask_BoolInput original_center_interpolation, qcm_mask_BoolInput neutral_dynamic_fade, qcm_mask_WordsInput r8, qcm_mask_WordsInput r85, qcm_mask_WordsInput r86, qcm_mask_WordsInput r89) { qcm_mask_Deb7ProfileInputs result_struct = {exact_deb7_hair_identity, original_center_interpolation, neutral_dynamic_fade, r8, r85, r86, r89}; return result_struct; }qcm_mask_Profile qcm_mask_deb7_profile(qcm_mask_Deb7ProfileInputs input) {
    uint issues = qcm_mask_qualification_issues(input.exact_deb7_hair_identity) |
        qcm_mask_qualification_issues(input.original_center_interpolation) |
        qcm_mask_qualification_issues(input.neutral_dynamic_fade);
    if (issues != 0u) { return qcm_mask_Profile_make(issues, false); }
    if (!input.r8.provided || !input.r85.provided || !input.r86.provided || !input.r89.provided) {
        return qcm_mask_Profile_make(qcm_mask_issue_missing, false);
    }
    // The prepass consumes atlas/center/scroll/spin, not body tint or gains.
    // Original COLOR routing accepts selectors 0..3, auto 4 and literal-one 5.
    uint selector = (input.r85.value.x >> 4u) & 7u;
    bool uv_domain = (input.r86.value.x >> 16u) == 0x0101u &&
        (input.r89.value.y >> 16u) == 0u && input.r89.value.z == 0u &&
        input.r89.value.w == 0x3c003c00u && (input.r85.value.y & 0x40000000u) == 0u;
    if (selector > 5u || !uv_domain) { return qcm_mask_Profile_make(qcm_mask_issue_profile, false); }
    return qcm_mask_Profile_make(0u, true);
}

// deb7 F508-615 selected UV branch: scales1/1, scroll0/0, spin0, tile1/1, no saturate.
// Input is the original-semantic preVS TEXCOORDS.xy center endpoint, explicitly qualified.
// Keep finite cb3[504].w and every original identity arithmetic group; no return-UV shortcut.
// This function body is the fixed qcm_mask_m9_uv body with only the entry name changed.
// Sharing is justified by complete deb7 original PS text mapping, not by its slot numbers.

qcm_mask_UV qcm_mask_deb7_uv(qcm_mask_Profile profile, qcm_mask_Vec2Input texcoords, qcm_mask_BoolInput original_texcoords_qualified, qcm_mask_ScalarInput scene504_w_time) {
    uint issues = profile.issues | qcm_mask_vec2_issues(texcoords) |
        qcm_mask_qualification_issues(original_texcoords_qualified) |
        qcm_mask_scalar_issues(scene504_w_time);
    if (!profile.valid) { return qcm_mask_uv_failure(issues | qcm_mask_issue_qualification); }
    if (issues != 0u) { return qcm_mask_uv_failure(issues); }
    precise float p340 = scene504_w_time.value * 0.0;
    precise float p341 = frac(p340);
    precise float p342 = scene504_w_time.value * 0.0;
    precise float p343 = frac(p342);
    precise float p344 = scene504_w_time.value * 0.0;
    precise float p345 = frac(p344);
    precise float p346 = p345 * asfloat(0x40c90fdbu);
    precise float p347 = sin(p346);
    precise float p348 = cos(p346);
    precise float p349 = -0.0 - p347;
    precise float p350 = texcoords.value.x + (-0.5);
    precise float p351 = texcoords.value.y + (-0.5);
    precise float p352 = 1.0 * p350;
    precise float p353 = 1.0 * p351;
    precise float p354 = p352 + 0.5;
    precise float p355 = p353 + 0.5;
    precise float p356 = p348 * p354;
    precise float p357 = mad(p349, p355, p356);
    precise float p358 = p347 * p354;
    precise float p359 = mad(p348, p355, p358);
    precise float p360 = p357 + p341;
    precise float p361 = p359 + p343;
    precise float2 value = float2(p360, p361); // %398/%399 -> %404/%405.
    if (!qcm_mask_finite2(value)) {
        return qcm_mask_uv_failure(qcm_mask_issue_numeric_domain);
    }
    return qcm_mask_UV_make(0u, true, value);
}