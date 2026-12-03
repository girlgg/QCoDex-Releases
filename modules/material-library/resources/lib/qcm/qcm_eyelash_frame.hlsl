// Pure c1 material frame-alpha kernels; all active upstream inputs are explicit.
// Main PS c1aac95173c9514a3faaff6afcbb7acd417c7a83402ad551c634375cf364d158.
// Prep PS 2f8bddf22f415739916c2379143c18578502b6cd7ec14609d041cd59d37e34a7.
// requires: qcm_eyelash_surface
// No resources, globals, scene defaults, light selection or fog implementation.
// Original source grouping is retained; whole native arithmetic/GPU equivalence
// is not claimed. The selected numeric profile elsewhere resolves no input here.
// Unsupported results and unevaluated affine fields are not material fallbacks.

static const uint qcm_eyelash_frame_missing_branch = 1u;
static const uint qcm_eyelash_frame_missing_ordinary_alpha = 2u;
static const uint qcm_eyelash_frame_missing_coefficients = 4u;
static const uint qcm_eyelash_frame_missing_material_terms = 8u;
static const uint qcm_eyelash_frame_missing_mode_word = 16u;
static const uint qcm_eyelash_frame_missing_media = 32u;
static const uint qcm_eyelash_frame_missing_target_scalar = 64u;

// Exact used CB3 components. These names describe their arithmetic role;
// no physical side/material effect is inferred from native parameter scalars.
// geometric_loss_cb24_z is used by main only, never validated/read by prep.
struct qcm_EyelashFrameCoefficients {
    bool resolved;
    float offset_cb23_y;
    float gain_cb23_z;
    float native_extra_cb23_w;
    float view_loss_cb24_y;
    float geometric_loss_cb24_z;
    float native_scalar_gain_cb24_w;
    float reference_cb25_x;
    float coverage_threshold_cb25_y;
    float media_scale_cb25_z;
};
qcm_EyelashFrameCoefficients qcm_EyelashFrameCoefficients_make(bool resolved, float offset_cb23_y, float gain_cb23_z, float native_extra_cb23_w, float view_loss_cb24_y, float geometric_loss_cb24_z, float native_scalar_gain_cb24_w, float reference_cb25_x, float coverage_threshold_cb25_y, float media_scale_cb25_z) { qcm_EyelashFrameCoefficients result_struct = {resolved, offset_cb23_y, gain_cb23_z, native_extra_cb23_w, view_loss_cb24_y, geometric_loss_cb24_z, native_scalar_gain_cb24_w, reference_cb25_x, coverage_threshold_cb25_y, media_scale_cb25_z}; return result_struct; }

struct qcm_EyelashMainFrameAlphaInputs {
    bool classification_resolved;
    uint classification_word_p3978;
    bool ordinary_alpha_resolved;
    float ordinary_alpha_p14880;
    bool material_terms_resolved;
    float own_nv_p6494;
    float geometric_visibility_p6460;
    float instance_scale_p14865;
    float accumulated_uncolored_diffuse_b_p14863;
    float native_scalar_p3889;
    float native_scalar_p3891;
    float native_scalar_p2905;
    float selected_response_p12528;
    bool mode_word_resolved;
    uint actual_gpu_c8_x;
    bool target_scalar_resolved;
    float native_target_p3890;
    bool media_resolved;
    // RAW %16762 before cb25.z*(media-1)+1. Do not pass completed %16770.
    float raw_media_p16762;
    qcm_EyelashFrameCoefficients coefficients;
};
qcm_EyelashMainFrameAlphaInputs qcm_EyelashMainFrameAlphaInputs_make(bool classification_resolved, uint classification_word_p3978, bool ordinary_alpha_resolved, float ordinary_alpha_p14880, bool material_terms_resolved, float own_nv_p6494, float geometric_visibility_p6460, float instance_scale_p14865, float accumulated_uncolored_diffuse_b_p14863, float native_scalar_p3889, float native_scalar_p3891, float native_scalar_p2905, float selected_response_p12528, bool mode_word_resolved, uint actual_gpu_c8_x, bool target_scalar_resolved, float native_target_p3890, bool media_resolved, float raw_media_p16762, qcm_EyelashFrameCoefficients coefficients) { qcm_EyelashMainFrameAlphaInputs result_struct = {classification_resolved, classification_word_p3978, ordinary_alpha_resolved, ordinary_alpha_p14880, material_terms_resolved, own_nv_p6494, geometric_visibility_p6460, instance_scale_p14865, accumulated_uncolored_diffuse_b_p14863, native_scalar_p3889, native_scalar_p3891, native_scalar_p2905, selected_response_p12528, mode_word_resolved, actual_gpu_c8_x, target_scalar_resolved, native_target_p3890, media_resolved, raw_media_p16762, coefficients}; return result_struct; }

struct qcm_EyelashMainFrameAlpha {
    qcm_EyelashStatus status;
    uint missing_inputs;
    bool global_branch;
    bool affine_evaluated;
    float uncolored_scaled_b_p14866;
    float native_material_term_p14898;
    float native_extra_term_p14899;
    float geometric_view_loss_p14902;
    float completed_media_p16770;
    float global_factor_p17271;
    float selected_target_p17279;
    float depth_blend_p17283;
    float global_contribution_p17285;
    float final_alpha_p17298;
};

struct qcm_EyelashPrepFrameAlphaInputs {
    bool classification_resolved;
    uint classification_word_p2651;
    bool ordinary_alpha_resolved;
    float ordinary_alpha_p4183;
    bool material_terms_resolved;
    float own_nv_p4125;
    float native_scalar_p1975;
    float native_scalar_p2599;
    float native_scalar_p2601;
    bool mode_word_resolved;
    uint actual_gpu_c8_x;
    bool target_scalar_resolved;
    float native_target_p2600;
    bool media_resolved;
    // RAW %5462 before cb25.z*(media-1)+1. Do not pass completed %5470.
    float raw_media_p5462;
    qcm_EyelashFrameCoefficients coefficients;
};
qcm_EyelashPrepFrameAlphaInputs qcm_EyelashPrepFrameAlphaInputs_make(bool classification_resolved, uint classification_word_p2651, bool ordinary_alpha_resolved, float ordinary_alpha_p4183, bool material_terms_resolved, float own_nv_p4125, float native_scalar_p1975, float native_scalar_p2599, float native_scalar_p2601, bool mode_word_resolved, uint actual_gpu_c8_x, bool target_scalar_resolved, float native_target_p2600, bool media_resolved, float raw_media_p5462, qcm_EyelashFrameCoefficients coefficients) { qcm_EyelashPrepFrameAlphaInputs result_struct = {classification_resolved, classification_word_p2651, ordinary_alpha_resolved, ordinary_alpha_p4183, material_terms_resolved, own_nv_p4125, native_scalar_p1975, native_scalar_p2599, native_scalar_p2601, mode_word_resolved, actual_gpu_c8_x, target_scalar_resolved, native_target_p2600, media_resolved, raw_media_p5462, coefficients}; return result_struct; }

struct qcm_EyelashPrepFrameAlpha {
    qcm_EyelashStatus status;
    uint missing_inputs;
    bool global_branch;
    bool affine_evaluated;
    float view_loss_p4187;
    float native_material_term_p4195;
    float native_extra_term_p4196;
    float completed_media_p5470;
    float scaled_affine_p5483;
    float selected_target_p5491;
    float depth_blend_p5496;
    float global_contribution_p5498;
    float final_alpha_p5501;
};

bool qcm_eyelash_frame_coefficients_finite(qcm_EyelashFrameCoefficients coefficients, bool require_geometric) {
    return qcm_eyelash_finite(coefficients.offset_cb23_y) &&
        qcm_eyelash_finite(coefficients.gain_cb23_z) &&
        qcm_eyelash_finite(coefficients.native_extra_cb23_w) &&
        qcm_eyelash_finite(coefficients.view_loss_cb24_y) &&
        (!require_geometric || qcm_eyelash_finite(coefficients.geometric_loss_cb24_z)) &&
        qcm_eyelash_finite(coefficients.native_scalar_gain_cb24_w) &&
        qcm_eyelash_finite(coefficients.reference_cb25_x) &&
        qcm_eyelash_finite(coefficients.coverage_threshold_cb25_y) &&
        qcm_eyelash_finite(coefficients.media_scale_cb25_z);
}

// Main %14881..14902, %16764..16770 and %17263..17286.
// This is the MATERIAL affine, not 7af/prep override or completed fog RGB.
// p6460=min(1,SAT(dot(SELFVIS0*SELFVIS1,unitGeometricN))) is provided exactly;
// uncolored accumulated diffuse B cannot be recovered by dividing tinted B.
// p12528 is the original selected scalar/phi, not luma of generic visibility.
// Branch-off returns only the valid ordinary alpha; affine_evaluated=false
// means all initialized affine/contribution fields must remain unused.
qcm_EyelashMainFrameAlpha qcm_eyelash_c1_main_global_alpha(qcm_EyelashMainFrameAlphaInputs inputs) {
    qcm_EyelashMainFrameAlpha result = (qcm_EyelashMainFrameAlpha)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches |
        qcm_eyelash_external_accumulation_resolve;
    if (!inputs.classification_resolved) {
        result.missing_inputs |= qcm_eyelash_frame_missing_branch;
    }
    if (!inputs.ordinary_alpha_resolved) {
        result.missing_inputs |= qcm_eyelash_frame_missing_ordinary_alpha;
    }
    if (result.missing_inputs != 0u) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
        return result;
    }
    if (!qcm_eyelash_finite(inputs.ordinary_alpha_p14880)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.global_branch = (inputs.classification_word_p3978 & 1u) != 0u;
    result.final_alpha_p17298 = inputs.ordinary_alpha_p14880;
    if (!result.global_branch) {
        result.status.supported = true;
        return result;
    }
    if (!inputs.coefficients.resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_coefficients; }
    if (!inputs.material_terms_resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_material_terms; }
    if (!inputs.mode_word_resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_mode_word; }
    if (!inputs.media_resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_media; }
    uint mode = (inputs.actual_gpu_c8_x >> 7u) & 7u;
    bool target_is_native_scalar = mode != 1u && mode != 2u;
    if (inputs.mode_word_resolved && target_is_native_scalar && !inputs.target_scalar_resolved) {
        result.missing_inputs |= qcm_eyelash_frame_missing_target_scalar;
    }
    if (result.missing_inputs != 0u) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
        return result;
    }
    if (!qcm_eyelash_frame_coefficients_finite(inputs.coefficients, true) ||
        !qcm_eyelash_unit(inputs.own_nv_p6494) || !qcm_eyelash_unit(inputs.geometric_visibility_p6460) ||
        !qcm_eyelash_finite(inputs.instance_scale_p14865) ||
        !qcm_eyelash_finite(inputs.accumulated_uncolored_diffuse_b_p14863) ||
        !qcm_eyelash_finite(inputs.native_scalar_p3889) || !qcm_eyelash_finite(inputs.native_scalar_p3891) ||
        !qcm_eyelash_finite(inputs.native_scalar_p2905) || !qcm_eyelash_finite(inputs.selected_response_p12528) ||
        !qcm_eyelash_finite(inputs.raw_media_p16762) ||
        (target_is_native_scalar && !qcm_eyelash_finite(inputs.native_target_p3890))) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    qcm_EyelashFrameCoefficients c = inputs.coefficients;
    precise float p14881 = 1.0 - inputs.own_nv_p6494;
    precise float p14884 = 1.0 - inputs.geometric_visibility_p6460;
    precise float p14886 = c.geometric_loss_cb24_z * p14884;
    precise float p14889 = 1.0 - inputs.native_scalar_p3891;
    precise float p14890 = clamp(p14889, 0.0, 1.0);
    precise float p14866 = inputs.instance_scale_p14865 * inputs.accumulated_uncolored_diffuse_b_p14863;
    precise float p14891 = p14866 + inputs.native_scalar_p3889;
    precise float p14893 = c.native_scalar_gain_cb24_w * inputs.native_scalar_p2905;
    precise float p14894 = 1.0 - inputs.selected_response_p12528;
    precise float p14895 = clamp(p14894, 0.0, 1.0);
    precise float p14896 = p14893 * p14895;
    precise float p14897 = p14891 + p14896;
    precise float p14898 = p14897 * inputs.native_scalar_p3891;
    precise float p14899 = p14890 * c.native_extra_cb23_w;
    precise float p14900 = p14881 * c.view_loss_cb24_y;
    precise float p14901 = asfloat(0x80000000u) - p14886;
    precise float p14902 = p14901 - p14900;
    precise float p16766 = inputs.raw_media_p16762 - 1.0;
    precise float p16767 = c.media_scale_cb25_z * p16766;
    precise float p16768 = p16767 + 1.0;
    precise float p17263 = p14902 - c.offset_cb23_y;
    precise float p17264 = p17263 + p14899;
    precise float p17265 = p17264 + p14898;
    precise float p17267 = p17265 * c.gain_cb23_z;
    precise float p17268 = max(p17267, 0.0);
    precise float p17269 = p17268 - c.reference_cb25_x;
    precise float p17270 = p17269 * p16768;
    precise float p17271 = p17270 + c.reference_cb25_x;
    precise float p17279 = 0.0; // Source mode2 constant, not a missing scalar fallback.
    if (mode == 1u) { p17279 = 1.0; }
    else if (mode != 2u) { p17279 = inputs.native_target_p3890; }
    precise float p17281 = p17271 - c.coverage_threshold_cb25_y;
    precise float p17282 = p17281 * 10.0;
    precise float p17283 = clamp(p17282, 0.0, 1.0);
    precise float p17284 = p17279 - inputs.ordinary_alpha_p14880;
    precise float p17285 = p17283 * p17284;
    precise float p17286 = p17285 + inputs.ordinary_alpha_p14880;
    if (!qcm_eyelash_finite(p14866) || !qcm_eyelash_finite(p14886) || !qcm_eyelash_finite(p14889) ||
        !qcm_eyelash_finite(p14891) || !qcm_eyelash_finite(p14893) || !qcm_eyelash_finite(p14894) ||
        !qcm_eyelash_finite(p14896) || !qcm_eyelash_finite(p14897) || !qcm_eyelash_finite(p14898) ||
        !qcm_eyelash_finite(p14899) || !qcm_eyelash_finite(p14900) || !qcm_eyelash_finite(p14901) ||
        !qcm_eyelash_finite(p14902) || !qcm_eyelash_finite(p16766) || !qcm_eyelash_finite(p16767) ||
        !qcm_eyelash_finite(p16768) || !qcm_eyelash_finite(p17263) || !qcm_eyelash_finite(p17264) ||
        !qcm_eyelash_finite(p17265) || !qcm_eyelash_finite(p17267) || !qcm_eyelash_finite(p17269) ||
        !qcm_eyelash_finite(p17270) || !qcm_eyelash_finite(p17271) || !qcm_eyelash_finite(p17281) ||
        !qcm_eyelash_finite(p17282) || !qcm_eyelash_finite(p17284) || !qcm_eyelash_finite(p17285) ||
        !qcm_eyelash_finite(p17286)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.uncolored_scaled_b_p14866 = p14866;
    result.native_material_term_p14898 = p14898;
    result.native_extra_term_p14899 = p14899;
    result.geometric_view_loss_p14902 = p14902;
    result.completed_media_p16770 = p16768;
    result.global_factor_p17271 = p17271;
    result.selected_target_p17279 = p17279;
    result.depth_blend_p17283 = p17283;
    result.global_contribution_p17285 = p17285;
    result.final_alpha_p17298 = p17286;
    result.affine_evaluated = true;
    result.status.supported = true;
    return result;
}

// Prep %4184..4196, %5464..5470 and %5472..5501 only. Independent own Nv,
// native scalars, raw media and ordinary T/coverage alpha; no main response.
// cb24.z/geometric loss and main untinted B/p12528 are absent from this formula.
// The source blend groups (cb25.x-cb25.y)+scaledAffine BEFORE multiplying10;
// do not replace it with main's (globalFactor-cb25.y) group.
qcm_EyelashPrepFrameAlpha qcm_eyelash_c1_prep_global_alpha(qcm_EyelashPrepFrameAlphaInputs inputs) {
    qcm_EyelashPrepFrameAlpha result = (qcm_EyelashPrepFrameAlpha)0;
    result.status.external_requirements = qcm_eyelash_external_preparation_depth_bins |
        qcm_eyelash_external_accumulation_resolve;
    if (!inputs.classification_resolved) {
        result.missing_inputs |= qcm_eyelash_frame_missing_branch;
    }
    if (!inputs.ordinary_alpha_resolved) {
        result.missing_inputs |= qcm_eyelash_frame_missing_ordinary_alpha;
    }
    if (result.missing_inputs != 0u) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
        return result;
    }
    if (!qcm_eyelash_finite(inputs.ordinary_alpha_p4183)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.global_branch = (inputs.classification_word_p2651 & 1u) != 0u;
    result.final_alpha_p5501 = inputs.ordinary_alpha_p4183;
    if (!result.global_branch) {
        result.status.supported = true;
        return result;
    }
    if (!inputs.coefficients.resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_coefficients; }
    if (!inputs.material_terms_resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_material_terms; }
    if (!inputs.mode_word_resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_mode_word; }
    if (!inputs.media_resolved) { result.missing_inputs |= qcm_eyelash_frame_missing_media; }
    uint mode = (inputs.actual_gpu_c8_x >> 7u) & 7u;
    bool target_is_native_scalar = mode != 1u && mode != 2u;
    if (inputs.mode_word_resolved && target_is_native_scalar && !inputs.target_scalar_resolved) {
        result.missing_inputs |= qcm_eyelash_frame_missing_target_scalar;
    }
    if (result.missing_inputs != 0u) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
        return result;
    }
    if (!qcm_eyelash_frame_coefficients_finite(inputs.coefficients, false) ||
        !qcm_eyelash_unit(inputs.own_nv_p4125) || !qcm_eyelash_finite(inputs.native_scalar_p1975) ||
        !qcm_eyelash_finite(inputs.native_scalar_p2599) || !qcm_eyelash_finite(inputs.native_scalar_p2601) ||
        !qcm_eyelash_finite(inputs.raw_media_p5462) ||
        (target_is_native_scalar && !qcm_eyelash_finite(inputs.native_target_p2600))) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    qcm_EyelashFrameCoefficients c = inputs.coefficients;
    precise float p4184 = 1.0 - inputs.own_nv_p4125;
    precise float p4187 = c.view_loss_cb24_y * p4184;
    precise float p4190 = 1.0 - inputs.native_scalar_p2601;
    precise float p4191 = clamp(p4190, 0.0, 1.0);
    precise float p4193 = c.native_scalar_gain_cb24_w * inputs.native_scalar_p1975;
    precise float p4194 = p4193 + inputs.native_scalar_p2599;
    precise float p4195 = p4194 * inputs.native_scalar_p2601;
    precise float p4196 = p4191 * c.native_extra_cb23_w;
    precise float p5466 = inputs.raw_media_p5462 - 1.0;
    precise float p5467 = c.media_scale_cb25_z * p5466;
    precise float p5468 = p5467 + 1.0;
    precise float p5475 = asfloat(0x80000000u) - p4187;
    precise float p5476 = p5475 - c.offset_cb23_y;
    precise float p5477 = p5476 + p4196;
    precise float p5478 = p5477 + p4195;
    precise float p5480 = p5478 * c.gain_cb23_z;
    precise float p5481 = max(p5480, 0.0);
    precise float p5482 = p5481 - c.reference_cb25_x;
    precise float p5483 = p5482 * p5468;
    precise float p5491 = 0.0; // Source mode2 constant, not a missing scalar fallback.
    if (mode == 1u) { p5491 = 1.0; }
    else if (mode != 2u) { p5491 = inputs.native_target_p2600; }
    precise float p5493 = c.reference_cb25_x - c.coverage_threshold_cb25_y;
    precise float p5494 = p5493 + p5483;
    precise float p5495 = p5494 * 10.0;
    precise float p5496 = clamp(p5495, 0.0, 1.0);
    precise float p5497 = p5491 - inputs.ordinary_alpha_p4183;
    precise float p5498 = p5496 * p5497;
    precise float p5499 = p5498 + inputs.ordinary_alpha_p4183;
    if (!qcm_eyelash_finite(p4187) || !qcm_eyelash_finite(p4190) || !qcm_eyelash_finite(p4193) ||
        !qcm_eyelash_finite(p4194) || !qcm_eyelash_finite(p4195) || !qcm_eyelash_finite(p4196) ||
        !qcm_eyelash_finite(p5466) || !qcm_eyelash_finite(p5467) || !qcm_eyelash_finite(p5468) ||
        !qcm_eyelash_finite(p5475) || !qcm_eyelash_finite(p5476) || !qcm_eyelash_finite(p5477) ||
        !qcm_eyelash_finite(p5478) || !qcm_eyelash_finite(p5480) || !qcm_eyelash_finite(p5482) ||
        !qcm_eyelash_finite(p5483) || !qcm_eyelash_finite(p5493) || !qcm_eyelash_finite(p5494) ||
        !qcm_eyelash_finite(p5495) || !qcm_eyelash_finite(p5497) || !qcm_eyelash_finite(p5498) ||
        !qcm_eyelash_finite(p5499)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.view_loss_p4187 = p4187;
    result.native_material_term_p4195 = p4195;
    result.native_extra_term_p4196 = p4196;
    result.completed_media_p5470 = p5468;
    result.scaled_affine_p5483 = p5483;
    result.selected_target_p5491 = p5491;
    result.depth_blend_p5496 = p5496;
    result.global_contribution_p5498 = p5498;
    result.final_alpha_p5501 = p5499;
    result.affine_evaluated = true;
    result.status.supported = true;
    return result;
}