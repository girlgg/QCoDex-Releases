// requires: qcm_mask
// Read-only pure COLOR0 scalar candidate; no bindings or shader entry points.
// Compose after baseline-shared/qcm_mask.wgsl, exact SHA a2776f5eb5e565b219b0c68dfd708ce3a61eb32874e39c4266ec00d390725651.
// This adds names only. It does not replace the old scalar1/locator0 result entry.
// Source V = original complete eeee/79934 VS text; P = ace2/deb7 PS text.
// V310-332 / V733-761 / V806 and P168 / P241-248 / P491-507 / P726-775 / P817-822.
// A qualified input can be an actual original endpoint OR an explicitly authored
// original-semantic preview endpoint. No input here proves a native GPU capture.
// Mesh packed_colors Absent is never a color-locator-zero qualification.
// All consumers require valid && issues == 0u. Failure payload fields are uncomputed.

static const uint qcm_mask_color_issue_depth_fade_pending = 128u;
static const uint qcm_mask_color_issue_dynamic_fade_pending = 256u;

struct qcm_mask_color_ProfileInputs {
    // Full GameIdentity, versioned payload and native PS/VS/layout
    // and untouched raw record are caller-owned qualifications, not a scene index.
    qcm_mask_BoolInput exact_source_identity;
    qcm_mask_WordsInput r8;
    qcm_mask_WordsInput r85;
};
qcm_mask_color_ProfileInputs qcm_mask_color_ProfileInputs_make(qcm_mask_BoolInput exact_source_identity, qcm_mask_WordsInput r8, qcm_mask_WordsInput r85) { qcm_mask_color_ProfileInputs result_struct = {exact_source_identity, r8, r85}; return result_struct; }struct qcm_mask_color_Profile { uint issues; bool valid; uint r8_x; uint selector; };
qcm_mask_color_Profile qcm_mask_color_Profile_make(uint issues, bool valid, uint r8_x, uint selector) { qcm_mask_color_Profile result_struct = {issues, valid, r8_x, selector}; return result_struct; }struct qcm_mask_color_VertexInputs {
    qcm_mask_U32Input color_locator;
    qcm_mask_BoolInput locator_endpoint_qualified;
    // Only required in the nonzero-locator path; exact U32, not RGBA floats.
    qcm_mask_U32Input packed_color_word;
    qcm_mask_BoolInput packed_color_endpoint_qualified;
};
qcm_mask_color_VertexInputs qcm_mask_color_VertexInputs_make(qcm_mask_U32Input color_locator, qcm_mask_BoolInput locator_endpoint_qualified, qcm_mask_U32Input packed_color_word, qcm_mask_BoolInput packed_color_endpoint_qualified) { qcm_mask_color_VertexInputs result_struct = {color_locator, locator_endpoint_qualified, packed_color_word, packed_color_endpoint_qualified}; return result_struct; }struct qcm_mask_color_VertexScalar {
    uint issues; bool valid; float value;
    bool packed_alpha_used; uint packed_alpha_u32;
};
qcm_mask_color_VertexScalar qcm_mask_color_VertexScalar_make(uint issues, bool valid, float value, bool packed_alpha_used, uint packed_alpha_u32) { qcm_mask_color_VertexScalar result_struct = {issues, valid, value, packed_alpha_used, packed_alpha_u32}; return result_struct; }struct qcm_mask_color_CenterInputs {
    qcm_mask_ScalarInput original_color_scalar;
    qcm_mask_BoolInput scalar_endpoint_qualified;
    // Original COLOR linear/default-center interpolation; no sample/centroid substitute.
    qcm_mask_BoolInput original_center_interpolation;
    // Separate original PS %92 branch, not the VS R8.x bit21 depth-fade gate.
    qcm_mask_BoolInput neutral_ps_dynamic_fade;
};
qcm_mask_color_CenterInputs qcm_mask_color_CenterInputs_make(qcm_mask_ScalarInput original_color_scalar, qcm_mask_BoolInput scalar_endpoint_qualified, qcm_mask_BoolInput original_center_interpolation, qcm_mask_BoolInput neutral_ps_dynamic_fade) { qcm_mask_color_CenterInputs result_struct = {original_color_scalar, scalar_endpoint_qualified, original_center_interpolation, neutral_ps_dynamic_fade}; return result_struct; }struct qcm_mask_color_CenterScalar { uint issues; bool valid; float value; };
qcm_mask_color_CenterScalar qcm_mask_color_CenterScalar_make(uint issues, bool valid, float value) { qcm_mask_color_CenterScalar result_struct = {issues, valid, value}; return result_struct; }qcm_mask_color_Profile qcm_mask_color_profile(qcm_mask_color_ProfileInputs input) {
    uint issues = qcm_mask_qualification_issues(input.exact_source_identity);
    if (!input.r8.provided || !input.r85.provided) { issues = issues | qcm_mask_issue_missing; }
    // Reject the known active-fade source branch explicitly before limiting profiles.
    if (input.r8.provided && (input.r8.value.x & 0x00200000u) != 0u) {
        issues = issues | qcm_mask_color_issue_depth_fade_pending;
    }
    if (issues != 0u) { return qcm_mask_color_Profile_make(issues, false, 0u, 0u); }
    // The original VS writes its same scalar to COLOR[0..3]. Auto selector4
    // reads slot0, selector5 is literal one, and 6/7 are outside that array.
    uint selector = (input.r85.value.x >> 4u) & 7u;
    if (selector > 5u) { return qcm_mask_color_Profile_make(qcm_mask_issue_profile, false, 0u, 0u); }
    return qcm_mask_color_Profile_make(0u, true, input.r8.value.x, selector);
}

qcm_mask_color_VertexScalar qcm_mask_color_vertex_scalar(qcm_mask_color_Profile profile, qcm_mask_color_VertexInputs input) {
    uint issues = profile.issues | qcm_mask_qualification_issues(input.locator_endpoint_qualified);
    if (!profile.valid) { issues = issues | qcm_mask_issue_qualification; }
    if (!input.color_locator.provided) { issues = issues | qcm_mask_issue_missing; }
    if (issues != 0u) { return qcm_mask_color_VertexScalar_make(issues, false, 0.0, false, 0u); }
    // V314-332: zero locator supplies literal1, never a missing-channel default.
    precise float p154 = 1.0;
    bool alpha_used = false;
    uint alpha_u32 = 0u;
    if (input.color_locator.value != 0u) {
        issues = qcm_mask_qualification_issues(input.packed_color_endpoint_qualified);
        if (!input.packed_color_word.provided) { issues = issues | qcm_mask_issue_missing; }
        if (issues != 0u) { return qcm_mask_color_VertexScalar_make(issues, false, 0.0, false, 0u); }
        // Endpoint is the original V325 %149 word after t26/t25 indirections.
        // No buffer address, synthetic lookup or clamp is constructed here.
        uint p150 = input.packed_color_word.value >> 24u;
        precise float p151 = float(p150);
        precise float p152 = p151 * asfloat(0x3b808081u);
        p154 = p152;
        alpha_used = true;
        alpha_u32 = p150;
    }
    // V751/V756/V761: current exact profiles prove depth-fade factor literal1.
    // Retain the original force-one select and final multiply. The accepted raw
    // profiles all have bit27 clear; this code does not qualify new raw profiles.
    precise float p535 = 1.0;
    precise float p540 = select((profile.r8_x & 0x08000000u) != 0u, 1.0, p154);
    precise float p545 = p535 * p540;
    return qcm_mask_color_VertexScalar_make(0u, true, select(profile.selector == 5u, 1.0, p545), alpha_used, alpha_u32);
}

uint qcm_mask_color_neutral_dynamic_fade_issues(qcm_mask_BoolInput input) {
    if (!input.provided) { return qcm_mask_issue_missing; }
    if (!input.value) { return qcm_mask_color_issue_dynamic_fade_pending; }
    return 0u;
}

// Caller-provided original center endpoint. Nonuniform producer transport must
// preserve original perspective/default-center interpolation externally. A finite
// center endpoint is not automatically in [0,1] at extrapolated MSAA edge centers.
// Qualification is source-semantic, not a claim that every finite value is native-reachable.
qcm_mask_color_CenterScalar qcm_mask_color_center_endpoint(qcm_mask_color_Profile profile, qcm_mask_color_CenterInputs input) {
    uint issues = profile.issues | qcm_mask_scalar_issues(input.original_color_scalar) |
        qcm_mask_qualification_issues(input.scalar_endpoint_qualified) |
        qcm_mask_qualification_issues(input.original_center_interpolation) |
        qcm_mask_color_neutral_dynamic_fade_issues(input.neutral_ps_dynamic_fade);
    if (!profile.valid) { issues = issues | qcm_mask_issue_qualification; }
    if (issues != 0u) { return qcm_mask_color_CenterScalar_make(issues, false, 0.0); }
    return qcm_mask_color_CenterScalar_make(0u, true, select(profile.selector == 5u, 1.0, input.original_color_scalar.value));
}

// Pure connection for an explicitly qualified constant producer across a primitive.
// This supports authored zero/nonzero locator + packed-alpha settings without a
// numeric interpolation model or a missing-channel-to-zero inference.
qcm_mask_color_CenterScalar qcm_mask_color_uniform_center_endpoint(qcm_mask_color_VertexScalar vertex, qcm_mask_BoolInput identical_producer_across_primitive, qcm_mask_BoolInput original_center_interpolation, qcm_mask_BoolInput neutral_ps_dynamic_fade) {
    uint issues = vertex.issues | qcm_mask_qualification_issues(identical_producer_across_primitive) |
        qcm_mask_qualification_issues(original_center_interpolation) |
        qcm_mask_color_neutral_dynamic_fade_issues(neutral_ps_dynamic_fade);
    if (!vertex.valid) { issues = issues | qcm_mask_issue_qualification; }
    if (vertex.valid && !qcm_mask_finite(vertex.value)) { issues = issues | qcm_mask_issue_nonfinite; }
    if (issues != 0u) { return qcm_mask_color_CenterScalar_make(issues, false, 0.0); }
    return qcm_mask_color_CenterScalar_make(0u, true, vertex.value);
}

// NEW general scalar result entry. Old qcm_mask_four_sample_result stays byte-identical.
// Original P754-759 groups, sample order0/1/2/3 and starting minimum1 are retained.
qcm_mask_Result qcm_mask_four_sample_result_general_scalar(qcm_mask_Taps taps, qcm_mask_Thresholds thresholds, qcm_mask_Vec4Input samples_r, qcm_mask_BoolInput native_samples_qualified, qcm_mask_color_CenterScalar center_scalar) {
    uint issues = taps.issues | thresholds.issues | qcm_mask_vec4_issues(samples_r) |
        qcm_mask_qualification_issues(native_samples_qualified) | center_scalar.issues;
    if (!taps.valid || !thresholds.valid || !center_scalar.valid) {
        issues = issues | qcm_mask_issue_qualification;
    }
    if (thresholds.valid && !qcm_mask_finite4(thresholds.value)) {
        issues = issues | qcm_mask_issue_nonfinite;
    }
    if (center_scalar.valid && !qcm_mask_finite(center_scalar.value)) {
        issues = issues | qcm_mask_issue_nonfinite;
    }
    if (issues != 0u) { return qcm_mask_result_failure(issues); }
    // This qualifies the actual BC4 UNORM SampleBias .r endpoint, not its product.
    // No scalar equality1, scalar range clamp, product saturation or epsilon test.
    if (any(samples_r.value < ((float4)(0.0))) || any(samples_r.value > ((float4)(1.0)))) {
        return qcm_mask_result_failure(qcm_mask_issue_range);
    }
    precise float m0 = samples_r.value.x * center_scalar.value;
    precise float minimum0 = min(m0, 1.0);
    uint bit0 = select(m0 > thresholds.value.x, 1u << 0u, 0u);
    uint coverage0 = bit0 | 0u;
    precise float m1 = samples_r.value.y * center_scalar.value;
    precise float minimum1 = min(m1, minimum0);
    uint bit1 = select(m1 > thresholds.value.y, 1u << 1u, 0u);
    uint coverage1 = bit1 | coverage0;
    precise float m2 = samples_r.value.z * center_scalar.value;
    precise float minimum2 = min(m2, minimum1);
    uint bit2 = select(m2 > thresholds.value.z, 1u << 2u, 0u);
    uint coverage2 = bit2 | coverage1;
    precise float m3 = samples_r.value.w * center_scalar.value;
    precise float minimum3 = min(m3, minimum2);
    uint bit3 = select(m3 > thresholds.value.w, 1u << 3u, 0u);
    uint coverage3 = bit3 | coverage2;
    uint minimum_bit = select(minimum3 < asfloat(0x3f7efeffu), 8u, 0u);
    return qcm_mask_Result_make(0u, true, coverage3, minimum3, minimum_bit, coverage3 == 0u);
}

// NEW name, original Target0 P817-822 packing order. A successful zero coverage
// is the original discard outcome; no uint metadata write is then performed.
// Packed normal uint Target1, native targets and pass schedule remain outside.
qcm_mask_Metadata qcm_mask_minimum_metadata_general_scalar(qcm_mask_Result mask, qcm_mask_U32Input original_triid) {
    if (!mask.valid || mask.issues != 0u) {
        return qcm_mask_Metadata_make(mask.issues | qcm_mask_issue_qualification, false, false, 0u);
    }
    if (mask.zero_coverage_discard) { return qcm_mask_Metadata_make(0u, true, false, 0u); }
    if (!original_triid.provided) {
        return qcm_mask_Metadata_make(qcm_mask_issue_missing, false, false, 0u);
    }
    uint p569 = original_triid.value | mask.minimum_metadata_bit;
    uint p570 = p569 | 32u;
    return qcm_mask_Metadata_make(0u, true, true, p570);
}