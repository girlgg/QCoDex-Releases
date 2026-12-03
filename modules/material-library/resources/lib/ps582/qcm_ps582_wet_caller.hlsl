// requires: qcm_ps582_own_emission, qcm_ps582_emission_wet, qcm_ps582_emission_wet_surface, qcm_ps582_initial_carry
// Own PS582 finite material composition, registered only by the private caller.
// Immutable formula sources: 177/186/196/199. Lighting after 3575 remains preview lighting.
// No resources, defaults, derivative operations or original-runtime qualification here.

// Exact non-C/E/N wet-loop phis. All 20 non-E components plus E's three
// components remain transported. These 13 complement State's C/E/N and coverage.
struct qcm_ps582_wc_Carry {
    uint issues; uint computed;
    float3 mfp2829; float s2832; float g2834; float ao2835;
    float3 values2836; float scalar2839; float scene2840;
    float scalar2841; float weight2842;
};
// Source 3531..3553, exactly 23 scalar payload components.
struct qcm_ps582_wc_Final {
    uint issues; uint computed;
    float3 normal3531; float3 colour3534; float3 emission3537;
    float3 mfp3540; float s3543; float coverage3544; float g3545; float ao3546;
    float3 values3547; float scalar3550; float scalar3551;
    float scalar3552; float scene3553;
};
struct qcm_ps582_wc_Response {
    uint issues; uint computed;
    float s_minus_tenth3554;
    float coefficient3556; float minimum3557; float3 cd3563;
    float3 f0_3572; float g3575;
};

qcm_ps582_wc_Carry qcm_ps582_wc_initial_carry(qcm_ps582_ic_Carry c, qcm_ps582_ic_Frame f) {
    qcm_ps582_wc_Carry r = (qcm_ps582_wc_Carry)0;
    r.issues = c.issues | f.issues;
    if ((c.computed != 1u || f.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // Exact F3591..3606 / loop phis2816..2842; no frame/generic substitution.
    r.mfp2829 = c.mfp2417; r.s2832 = c.s2423; r.g2834 = c.g2425; r.ao2835 = c.blue2426;
    r.values2836 = float3(c.scalar2427, c.scalar2429, c.exec2430);
    r.scalar2839 = c.scalar2431; r.scene2840 = f.scalar2500;
    r.scalar2841 = f.scalar2569; r.weight2842 = f.scalar2579;
    r.computed = 1u; return r;
}

qcm_ps582_wc_Carry qcm_ps582_wc_record_carry(qcm_ps582_wc_Carry previous,
    qcm_ps582_w_RecordGeometry g, qcm_ps582_w_Weight w,
    qcm_ps582_ws_Result surface) {
    qcm_ps582_wc_Carry r = (qcm_ps582_wc_Carry)0;
    r.issues = previous.issues | g.issues;
    if ((previous.computed != 1u || g.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((g.accepted3006 != 1u)) { return previous; }
    r.issues = r.issues | w.issues;
    if ((w.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u)) { return previous; }
    r.issues = r.issues | surface.issues;
    if ((surface.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // All original 3713..3733 result phis, alongside 186's exact C/E/N/coverage fold.
    r.mfp2829 = surface.mfp3368; r.s2832 = surface.scalar3320;
    r.g2834 = surface.scalar3375; r.ao2835 = surface.scalar3378;
    r.values2836 = surface.values3322; r.scalar2839 = surface.scalar3328;
    r.scene2840 = surface.scalar3395; r.scalar2841 = surface.scalar3397;
    r.weight2842 = surface.scalar3398; r.computed = 1u; return r;
}

qcm_ps582_wc_Final qcm_ps582_wc_final(qcm_ps582_w_Eligibility e, qcm_ps582_w_Finish finish,
    qcm_ps582_wc_Carry initial, qcm_ps582_wc_Carry completed) {
    qcm_ps582_wc_Final r = (qcm_ps582_wc_Final)0;
    r.issues = e.issues | finish.issues | initial.issues;
    if ((e.computed != 1u || finish.computed != 1u || initial.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    qcm_ps582_wc_Carry c = initial;
    if ((e.enabled == 1u)) {
        r.issues = r.issues | completed.issues;
        if ((completed.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
        if ((r.issues != 0u)) { return r; }
        c = completed;
    }
    r.normal3531 = finish.normal3531; r.colour3534 = finish.colour3534;
    r.emission3537 = finish.emission3537; r.coverage3544 = finish.coverage3544;
    r.mfp3540 = c.mfp2829; r.s3543 = c.s2832; r.g3545 = c.g2834; r.ao3546 = c.ao2835;
    r.values3547 = c.values2836; r.scalar3550 = c.scalar2839;
    r.scalar3551 = c.scalar2841; r.scalar3552 = c.weight2842; r.scene3553 = c.scene2840;
    r.computed = 1u; return r;
}

qcm_ps582_wc_Response qcm_ps582_wc_response(qcm_ps582_wc_Final c) {
    qcm_ps582_wc_Response r = (qcm_ps582_wc_Response)0;
    r.issues = c.issues;
    if ((c.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(c.s3543) || !qcm_ps582_e_finite(c.g3545)
        || !qcm_ps582_e_finite3(c.colour3534))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Own F4389..4410 / SSA3554..3575. Exact float constants from own DXIL double literals.
    precise float v3554 = c.s3543 + asfloat(0xbdcccccdu);
    if ((!qcm_ps582_e_finite(v3554))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3555 = clamp(v3554,0.0,1.0);
    precise float v3556 = v3555 * asfloat(0x3f8e38e4u);
    precise float v3557 = min(c.s3543,asfloat(0x3dcccccdu));
    precise float v3558 = 1.0 - v3556;
    if ((!qcm_ps582_e_finite(v3556) || !qcm_ps582_e_finite(v3557) || !qcm_ps582_e_finite(v3558))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3559 = clamp(v3558,0.0,1.0);
    precise float v3560 = v3559 * c.colour3534.x;
    precise float v3561 = v3559 * c.colour3534.y;
    precise float v3562 = v3559 * c.colour3534.z;
    if ((!qcm_ps582_e_finite3(float3(v3560, v3561, v3562)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3563 = clamp(v3560,0.0,1.0); precise float v3564 = clamp(v3561,0.0,1.0); precise float v3565 = clamp(v3562,0.0,1.0);
    precise float v3566 = v3556 * c.colour3534.x; precise float v3567 = v3556 * c.colour3534.y; precise float v3568 = v3556 * c.colour3534.z;
    precise float v3569 = v3566 + v3557; precise float v3570 = v3567 + v3557; precise float v3571 = v3568 + v3557;
    if ((!qcm_ps582_e_finite3(float3(v3566, v3567, v3568))
        || !qcm_ps582_e_finite3(float3(v3569, v3570, v3571)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3572 = clamp(v3569,0.0,1.0); precise float v3573 = clamp(v3570,0.0,1.0); precise float v3574 = clamp(v3571,0.0,1.0);
    precise float v3575 = clamp(c.g3545,0.0,1.0);
    r.s_minus_tenth3554 = v3554;
    r.coefficient3556 = v3556; r.minimum3557 = v3557;
    r.cd3563 = float3(v3563, v3564, v3565); r.f0_3572 = float3(v3572, v3573, v3574);
    r.g3575 = v3575; r.computed = 1u; return r;
}
