// Explicit ordinary-stage c1 alpha; no global branch is selected or overridden.
// Main PS c1aac95173c9514a3faaff6afcbb7acd417c7a83402ad551c634375cf364d158.
// Prep PS 2f8bddf22f415739916c2379143c18578502b6cd7ec14609d041cd59d37e34a7.
// requires: qcm_eyelash_surface
// Caller must establish exact LOD0 identity and bit20-clear ordinary selection.
// Completed main/prep coverage is independently resolved by the surface helper.
// These functions return BEFORE the independent classification-bit0 branch.
// Global-on and global-off callers use the same valid ordinary-stage result.
// No resources, global contribution, frame default, discard or optical deposit.
//
// supported is this operation's checked finite source domain, not completion of
// the material or proof of original GPU arithmetic. Source groups are retained;
// fast-DXIL/native rounding and compiler contraction are not reproduced here.
// Unsupported outputs are unusable; initialized fields are not native defaults.
// Preserve both coverage groups and original float 1/3 word, not coverage squared.

struct qcm_EyelashOrdinaryMainAlphaInputs {
    bool ordinary_branch_selected_and_resolved;
    bool q_a_resolved;
    // Own completed %9591..9593 and %9555; no other PS's response is accepted.
    float3 q_p9591;
    float a_p9555;
};
qcm_EyelashOrdinaryMainAlphaInputs qcm_EyelashOrdinaryMainAlphaInputs_make(bool ordinary_branch_selected_and_resolved, bool q_a_resolved, float3 q_p9591, float a_p9555) { qcm_EyelashOrdinaryMainAlphaInputs result_struct = {ordinary_branch_selected_and_resolved, q_a_resolved, q_p9591, a_p9555}; return result_struct; }

struct qcm_EyelashOrdinaryMainAlpha {
    qcm_EyelashStatus status;
    float3 q_a_p9629_9625_9621;
    float3 first_delta_p9630_9626_9622;
    float3 first_product_p9631_9627_9623;
    // RGB %9632/%9628/%9624 -> ordinary phi %9640..9642.
    float3 first_coverage_p9640;
    float3 second_delta_p14870;
    float3 second_product_p14873;
    float3 second_coverage_p14876;
    float mean_p14879;
    float ordinary_alpha_p14880;
};

struct qcm_EyelashOrdinaryPrepAlphaInputs {
    bool ordinary_branch_selected_and_resolved;
    bool transmission_resolved;
    // OWN prep final %4156..4158, not main Q, Q*A, or a neutral substitute.
    float3 transmission_p4156;
};
qcm_EyelashOrdinaryPrepAlphaInputs qcm_EyelashOrdinaryPrepAlphaInputs_make(bool ordinary_branch_selected_and_resolved, bool transmission_resolved, float3 transmission_p4156) { qcm_EyelashOrdinaryPrepAlphaInputs result_struct = {ordinary_branch_selected_and_resolved, transmission_resolved, transmission_p4156}; return result_struct; }

struct qcm_EyelashOrdinaryPrepAlpha {
    qcm_EyelashStatus status;
    float3 first_delta_p4159;
    float3 first_product_p4162;
    // %4165..4167 -> ordinary phi %4170..4172.
    float3 first_coverage_p4165;
    float3 second_delta_p4173;
    float3 second_product_p4176;
    float3 second_coverage_p4179;
    float mean_p4182;
    float ordinary_alpha_p4183;
};

// Original main ordinary branch %9590: %9621..9632, phi %9640..9642;
// second group %14870..14880. Vector fields always retain RGB lane order.
// No global flag is required, fabricated, or passed to a completed-alpha helper.
qcm_EyelashOrdinaryMainAlpha qcm_eyelash_c1_main_ordinary_alpha(qcm_EyelashCoverage coverage, qcm_EyelashOrdinaryMainAlphaInputs inputs) {
    qcm_EyelashOrdinaryMainAlpha result = (qcm_EyelashOrdinaryMainAlpha)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches |
        qcm_eyelash_external_accumulation_resolve;
    result.status.issues = coverage.status.issues;
    if (!coverage.status.supported || !inputs.ordinary_branch_selected_and_resolved ||
        !inputs.q_a_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    precise float c = coverage.completed_coverage;
    if (!qcm_eyelash_finite(c) || !qcm_eyelash_finite3(inputs.q_p9591) ||
        !qcm_eyelash_finite(inputs.a_p9555)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }

    // First source group is emitted B, G, R; reconstruct RGB only after it.
    precise float p9621 = inputs.q_p9591.z * inputs.a_p9555;
    precise float p9622 = p9621 + (-1.0);
    precise float p9623 = p9622 * c;
    precise float p9624 = p9623 + 1.0;
    precise float p9625 = inputs.q_p9591.y * inputs.a_p9555;
    precise float p9626 = p9625 + (-1.0);
    precise float p9627 = p9626 * c;
    precise float p9628 = p9627 + 1.0;
    precise float p9629 = inputs.q_p9591.x * inputs.a_p9555;
    precise float p9630 = p9629 + (-1.0);
    precise float p9631 = p9630 * c;
    precise float p9632 = p9631 + 1.0;
    result.q_a_p9629_9625_9621 = float3(p9629, p9625, p9621);
    result.first_delta_p9630_9626_9622 = float3(p9630, p9626, p9622);
    result.first_product_p9631_9627_9623 = float3(p9631, p9627, p9623);
    result.first_coverage_p9640 = float3(p9632, p9628, p9624);

    // Separate second source group, not a c*c substitution.
    precise float p14870 = result.first_coverage_p9640.x + (-1.0);
    precise float p14871 = result.first_coverage_p9640.y + (-1.0);
    precise float p14872 = result.first_coverage_p9640.z + (-1.0);
    precise float p14873 = p14870 * c;
    precise float p14874 = p14871 * c;
    precise float p14875 = p14872 * c;
    precise float p14876 = p14873 + 1.0;
    precise float p14877 = p14874 + 1.0;
    precise float p14878 = p14875 + 1.0;
    result.second_delta_p14870 = float3(p14870, p14871, p14872);
    result.second_product_p14873 = float3(p14873, p14874, p14875);
    result.second_coverage_p14876 = float3(p14876, p14877, p14878);
    result.mean_p14879 = dot(result.second_coverage_p14876, ((float3)(asfloat(0x3eaaaaabu))));
    result.ordinary_alpha_p14880 = 1.0 - result.mean_p14879;

    if (!qcm_eyelash_finite3(result.q_a_p9629_9625_9621) ||
        !qcm_eyelash_finite3(result.first_delta_p9630_9626_9622) ||
        !qcm_eyelash_finite3(result.first_product_p9631_9627_9623) ||
        !qcm_eyelash_finite3(result.first_coverage_p9640) ||
        !qcm_eyelash_finite3(result.second_delta_p14870) ||
        !qcm_eyelash_finite3(result.second_product_p14873) ||
        !qcm_eyelash_finite3(result.second_coverage_p14876) ||
        !qcm_eyelash_finite(result.mean_p14879) || !qcm_eyelash_finite(result.ordinary_alpha_p14880)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.status.supported = true;
    return result;
}

// Original prep ordinary %4155: %4159..4167, phi %4170..4172;
// independent second group %4173..4183. No main A or lighting energy is applied.
qcm_EyelashOrdinaryPrepAlpha qcm_eyelash_c1_prep_ordinary_alpha(qcm_EyelashCoverage coverage, qcm_EyelashOrdinaryPrepAlphaInputs inputs) {
    qcm_EyelashOrdinaryPrepAlpha result = (qcm_EyelashOrdinaryPrepAlpha)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches |
        qcm_eyelash_external_preparation_depth_bins | qcm_eyelash_external_accumulation_resolve;
    result.status.issues = coverage.status.issues;
    if (!coverage.status.supported || !inputs.ordinary_branch_selected_and_resolved ||
        !inputs.transmission_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    precise float c = coverage.completed_coverage;
    if (!qcm_eyelash_finite(c) || !qcm_eyelash_finite3(inputs.transmission_p4156)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }

    precise float p4159 = inputs.transmission_p4156.x + (-1.0);
    precise float p4160 = inputs.transmission_p4156.y + (-1.0);
    precise float p4161 = inputs.transmission_p4156.z + (-1.0);
    precise float p4162 = p4159 * c;
    precise float p4163 = p4160 * c;
    precise float p4164 = p4161 * c;
    precise float p4165 = p4162 + 1.0;
    precise float p4166 = p4163 + 1.0;
    precise float p4167 = p4164 + 1.0;
    result.first_delta_p4159 = float3(p4159, p4160, p4161);
    result.first_product_p4162 = float3(p4162, p4163, p4164);
    result.first_coverage_p4165 = float3(p4165, p4166, p4167);

    // p4170..4172 select the ordinary first group, not the bit20 bypass ones.
    precise float p4173 = result.first_coverage_p4165.x + (-1.0);
    precise float p4174 = result.first_coverage_p4165.y + (-1.0);
    precise float p4175 = result.first_coverage_p4165.z + (-1.0);
    precise float p4176 = p4173 * c;
    precise float p4177 = p4174 * c;
    precise float p4178 = p4175 * c;
    precise float p4179 = p4176 + 1.0;
    precise float p4180 = p4177 + 1.0;
    precise float p4181 = p4178 + 1.0;
    result.second_delta_p4173 = float3(p4173, p4174, p4175);
    result.second_product_p4176 = float3(p4176, p4177, p4178);
    result.second_coverage_p4179 = float3(p4179, p4180, p4181);
    result.mean_p4182 = dot(result.second_coverage_p4179, ((float3)(asfloat(0x3eaaaaabu))));
    result.ordinary_alpha_p4183 = 1.0 - result.mean_p4182;

    if (!qcm_eyelash_finite3(result.first_delta_p4159) ||
        !qcm_eyelash_finite3(result.first_product_p4162) ||
        !qcm_eyelash_finite3(result.first_coverage_p4165) ||
        !qcm_eyelash_finite3(result.second_delta_p4173) ||
        !qcm_eyelash_finite3(result.second_product_p4176) ||
        !qcm_eyelash_finite3(result.second_coverage_p4179) ||
        !qcm_eyelash_finite(result.mean_p4182) || !qcm_eyelash_finite(result.ordinary_alpha_p4183)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.status.supported = true;
    return result;
}