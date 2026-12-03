// Pure c1 material-lighting reference for the two evidenced Valeria LOD0 records.
// Main full PS c1aac95173c9514a3faaff6afcbb7acd417c7a83402ad551c634375cf364d158;
// preparation full PS 2f8bddf22f415739916c2379143c18578502b6cd7ec14609d041cd59d37e34a7.
// requires: qcm_eyelash_surface, qcm_cached_numeric
// No resources, parameter blocks, entry points, global lighting or scene defaults.
// Native field/SSA labels are retained where their physical meaning is unproved.
// Caller must establish complete GameIdentity/techset/full PS and actual draw
// inputs. File words alone do not establish instance/frame/aux/decal branches.
// supported covers the named operation and its stated finite input domain only.
// Failed outputs are unconsumable; their zero initialization is not a fallback.
// c1 has independently evidenced cached SM120 fixed kernels. Shared numeric
// helpers are reused on that c1 evidence, not on assumed PS7af/f586 equivalence.
// Remaining arithmetic/intrinsics follow source grouping, not proved original
// fast-DXIL/driver bit identity. No original game/GPU outputs were observed.

struct qcm_EyelashLightingScalar {
    qcm_EyelashStatus status;
    float value;
};

struct qcm_EyelashLightingVector {
    qcm_EyelashStatus status;
    float3 value;
};

struct qcm_EyelashLightingEnergy {
    qcm_EyelashStatus status;
    float3 rgb;
    float remainder;
};

struct qcm_EyelashViewEnergy {
    qcm_EyelashLightingEnergy energy;
    float multiscatter_p6778;
};

struct qcm_EyelashLightingFrame {
    qcm_EyelashStatus status;
    float3 normal_p5715;
    float3 view_p888;
    float3 incident_p887;
    float raw_nv_p6493;
    float nv_p6494;
    float3 reflection_p6500;
    float roughness_p6453;
};

// These are independently completed native values, AFTER their instance,
// auxiliary/decal/wetness and original chroma branch. No side scalar is renamed
// into a generic translucency/subsurface effect. h is a separate exact domain.
struct qcm_EyelashLightingMaterial {
    qcm_EyelashStatus status;
    float3 f0_p5712;
    float3 diffuse_p6717;
    float3 color_p5718;
    float3 side_rgb_p2745;
    float p5722;
    float p5723;
    float p5724;
    float p5725;
    float p5150;
};

struct qcm_EyelashViewResponseInputs {
    bool resolved;
    // Original T4(t11,space1) float records @32 and @48, not guessed defaults.
    float4 record_p9313;
    float4 record_p9318;
    float spatial_p9389;
    float spatial_p9390;
    float cb3_7_x_p9440;
    // Distinct variable-affine kernel %9437 -> SAT %9439: NOT material h=0.
    bool frame_power_p9439_resolved;
    float frame_power_p9439;
    float3 reflected_radiance_p9302;
    float3 additive_p3875;
    float coverage_p3882;
};
qcm_EyelashViewResponseInputs qcm_EyelashViewResponseInputs_make(bool resolved, float4 record_p9313, float4 record_p9318, float spatial_p9389, float spatial_p9390, float cb3_7_x_p9440, bool frame_power_p9439_resolved, float frame_power_p9439, float3 reflected_radiance_p9302, float3 additive_p3875, float coverage_p3882) { qcm_EyelashViewResponseInputs result_struct = {resolved, record_p9313, record_p9318, spatial_p9389, spatial_p9390, cb3_7_x_p9440, frame_power_p9439_resolved, frame_power_p9439, reflected_radiance_p9302, additive_p3875, coverage_p3882}; return result_struct; }

struct qcm_EyelashViewResponse {
    qcm_EyelashStatus status;
    float side_weight_p9547;
    float retain_p9554;
    float a_p9555;
    float diffuse_shape_p9493;
    float extra_p9502;
    float3 specular_p9634;
    float3 diffuse_p9637;
};

// Provider verifies the two exact file records. The caller additionally proves
// current GPU material record/h and selects the c1 compiler-backed numeric
// profile. Only exact +0 h is covered; -0/arbitrary h is not silently converted.
qcm_EyelashStatus qcm_eyelash_c1_lighting_h0_support(qcm_EyelashC1Record record, bool gpu_record_and_h_resolved, uint material_h_p2762_word, uint actual_gpu_c8_z, bool cached_numeric_profile_selected) {
    qcm_EyelashStatus status = qcm_eyelash_c1_file_support(record);
    status.external_requirements |= qcm_eyelash_external_aux_decal_wetness |
        qcm_eyelash_external_frame_branches | qcm_eyelash_external_c1_lighting;
    if (!gpu_record_and_h_resolved || !cached_numeric_profile_selected) {
        status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (material_h_p2762_word != 0u) {
        status.issues |= qcm_eyelash_issue_domain;
    }
    // This reference's view energy/A chain is the ordinary bit20-clear branch.
    // The source bit20-set route has separate initial accumulator/alpha phis;
    // it is recorded in the contract and not made ordinary by a file guard.
    if ((actual_gpu_c8_z & 0x00100000u) != 0u) {
        status.issues |= qcm_eyelash_issue_unresolved;
    }
    status.supported = status.issues == 0u;
    return status;
}

qcm_EyelashLightingMaterial qcm_eyelash_c1_completed_lighting_material(qcm_EyelashStatus domain, bool completed_inputs_resolved, float3 f0_p5712_and_p6492, float3 diffuse_p6717, float3 color_p5718, float3 side_rgb_p2745, float p5722, float p5723, float p5724, float p5725, float p5150) {
    qcm_EyelashLightingMaterial result = (qcm_EyelashLightingMaterial)0;
    result.status = domain;
    result.status.supported = false;
    if (!domain.supported || !completed_inputs_resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_finite3(f0_p5712_and_p6492) || !qcm_eyelash_finite3(diffuse_p6717) ||
        !qcm_eyelash_finite3(color_p5718) || !qcm_eyelash_finite3(side_rgb_p2745) ||
        !qcm_eyelash_finite(p5722) || !qcm_eyelash_finite(p5723) || !qcm_eyelash_finite(p5724) ||
        !qcm_eyelash_finite(p5725) || !qcm_eyelash_finite(p5150)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    result.f0_p5712 = f0_p5712_and_p6492;
    result.diffuse_p6717 = diffuse_p6717;
    result.color_p5718 = color_p5718;
    result.side_rgb_p2745 = side_rgb_p2745;
    result.p5722 = p5722;
    result.p5723 = p5723;
    result.p5724 = p5724;
    result.p5725 = p5725;
    result.p5150 = p5150;
    result.status.supported = true;
    return result;
}

bool qcm_eyelash_c1_nonnegative_word_domain(float x) {
    // Original signed nsw bit arithmetic is defined in this nonnegative finite
    // word domain. In particular -0 is not repaired to +0 before interpretation.
    return asuint(x) <= 0x7f7fffffu;
}

// Preconditions: nonnegative finite word domain. Source arithmetic shift/add,
// subtraction and magic constants are retained; no mathematical sqrt/rcp.
float qcm_eyelash_c1_bit_sqrt(float x) {
    int shifted = asint(x) >> 1u;
    return asfloat(shifted + 532487669);
}

float qcm_eyelash_c1_bit_rcp(float x) {
    return asfloat(2129859010 - asint(x));
}

float qcm_eyelash_c1_bit_rsqrt(float x) {
    return asfloat(1597463007 - (asint(x) >> 1u));
}

bool qcm_eyelash_c1_positive_length(float3 v) {
    precise float squared = dot(v, v);
    return qcm_eyelash_finite3(v) && qcm_eyelash_finite(squared) && squared > 0.0;
}

// Precondition: positive finite squared length. This is source Rsqrt * vector,
// distinct from the integer bit-rsqrt used in the local-light geometry below.
float3 qcm_eyelash_c1_source_normalize(float3 v) {
    return rsqrt(dot(v, v)) * v;
}

qcm_EyelashLightingScalar qcm_eyelash_c1_geometry_roughness(bool resolved, float g_p5721, float3 signed_raw_geometric_normal_p246, float3 coarse_dx_of_unit_geometric_normal, float3 coarse_dy_of_unit_geometric_normal, float cb2_9_z_p5729) {
    qcm_EyelashLightingScalar result = (qcm_EyelashLightingScalar)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches;
    if (!resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite(g_p5721) || !qcm_eyelash_finite(cb2_9_z_p5729) ||
        !qcm_eyelash_c1_positive_length(signed_raw_geometric_normal_p246) ||
        !qcm_eyelash_finite3(coarse_dx_of_unit_geometric_normal) ||
        !qcm_eyelash_finite3(coarse_dy_of_unit_geometric_normal)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float3 n = qcm_eyelash_c1_source_normalize(signed_raw_geometric_normal_p246);
    precise float p5761 = max(1.0 - g_p5721, asfloat(0x3cf5c28fu));
    precise float p5762 = p5761 * p5761;
    precise float p6418 = cb2_9_z_p5729 * asfloat(0x3eb504f3u);
    precise float3 p6431 = abs(coarse_dy_of_unit_geometric_normal) + abs(coarse_dx_of_unit_geometric_normal);
    precise float3 p6437 = p6431 * p6418 + n;
    if (!qcm_eyelash_c1_positive_length(p6437)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p6445 = dot(qcm_eyelash_c1_source_normalize(p6437), n);
    precise float p6447 = p5762 * p5762;
    precise float p6448 = (p6445 + (-1.0)) * asfloat(0x3c5e5bd8u);
    precise float p6450 = max(p6447 - p6448, 0.0);
    // Original has log2(0) capability; this pure finite operation explicitly
    // declines that domain instead of adding an epsilon or changing the formula.
    if (!qcm_eyelash_finite(p6450) || !(p6450 > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.value = exp2(log2(p6450) * 0.25);
    result.status.supported = qcm_eyelash_finite(result.value);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

qcm_EyelashLightingFrame qcm_eyelash_c1_lighting_frame(qcm_EyelashStatus domain, bool resolved, float3 completed_normal_p5715, float3 view_p888, float3 incident_p887, float roughness_p6453) {
    qcm_EyelashLightingFrame result = (qcm_EyelashLightingFrame)0;
    result.status = domain;
    result.status.supported = false;
    if (!domain.supported || !resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_c1_positive_length(completed_normal_p5715) || !qcm_eyelash_finite3(view_p888) ||
        !qcm_eyelash_finite3(incident_p887) || !qcm_eyelash_finite(roughness_p6453)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    result.normal_p5715 = completed_normal_p5715;
    result.view_p888 = view_p888;
    result.incident_p887 = incident_p887;
    result.roughness_p6453 = roughness_p6453;
    // Do not normalize raw completed N again before these original dot products.
    result.raw_nv_p6493 = dot(completed_normal_p5715, view_p888);
    result.nv_p6494 = clamp(result.raw_nv_p6493, 0.0, 1.0);
    precise float twice_dot = dot(incident_p887, completed_normal_p5715) * 2.0;
    result.reflection_p6500 = incident_p887 - twice_dot * completed_normal_p5715;
    result.status.supported = qcm_eyelash_finite(result.raw_nv_p6493) &&
        qcm_eyelash_finite3(result.reflection_p6500);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// Native T16 t31,space2 / s3, sampleLevel LOD0. Caller supplies actual sampled
// AB coefficients. Native T38 t32,space2 / s3 samples (p5723,Nv/rawNL/absVH).
float2 qcm_eyelash_c1_energy_lut_uv(float dot_coordinate, float smoothness_coordinate) {
    return float2(dot_coordinate * 0.984375 + 0.0078125, smoothness_coordinate * 0.984375 + 0.0078125);
}

float2 qcm_eyelash_c1_film_lut_uv(float p5723, float dot_coordinate) {
    return float2(p5723, dot_coordinate);
}

qcm_EyelashLightingEnergy qcm_eyelash_c1_sampled_energy(bool resolved, float3 f0, float2 sampled_ab, float p5723, bool film_sample_resolved, float3 sampled_film_rgb) {
    qcm_EyelashLightingEnergy result = (qcm_EyelashLightingEnergy)0;
    result.status.external_requirements = qcm_eyelash_external_sampling;
    if (!resolved || ((p5723 > 0.0) && !film_sample_resolved)) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(f0) || !qcm_eyelash_finite2(sampled_ab) || !qcm_eyelash_finite(p5723) ||
        ((p5723 > 0.0) && !qcm_eyelash_finite3(sampled_film_rgb))) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float3 base = sampled_ab.x * f0 + ((float3)(sampled_ab.y));
    result.rgb = base;
    if (p5723 > 0.0) {
        precise float3 first = (f0 * 4.0) * (((float3)(1.0)) - f0);
        precise float3 correction = first * (sampled_film_rgb + ((float3)(-0.5)));
        result.rgb = clamp(correction + base, ((float3)(0.0)), ((float3)(1.0)));
    }
    // Ordinary energy has NO source SAT; do not force it into [0,1].
    result.remainder = 1.0 - max(result.rgb.x, max(result.rgb.y, result.rgb.z));
    result.status.supported = qcm_eyelash_finite3(result.rgb) && qcm_eyelash_finite(result.remainder);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

qcm_EyelashViewEnergy qcm_eyelash_c1_view_energy(bool resolved, float3 f0, float2 sampled_ab, float p5723, bool film_sample_resolved, float3 sampled_film_rgb) {
    qcm_EyelashViewEnergy result = (qcm_EyelashViewEnergy)0;
    result.energy = qcm_eyelash_c1_sampled_energy(resolved, f0, sampled_ab, p5723,
        film_sample_resolved, sampled_film_rgb);
    if (!result.energy.status.supported) { return result; }
    precise float denominator = sampled_ab.x + sampled_ab.y;
    if (!qcm_eyelash_finite(denominator) || denominator == 0.0) {
        result.energy.status.supported = false;
        result.energy.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.multiscatter_p6778 = 1.0 / denominator + (-1.0);
    if (!qcm_eyelash_finite(result.multiscatter_p6778)) {
        result.energy.status.supported = false;
        result.energy.status.issues |= qcm_eyelash_issue_domain;
    }
    return result;
}

struct qcm_EyelashSpatialResponse {
    qcm_EyelashStatus status;
    float p9389;
    float p9390;
};

// Main %9323..9390. Packed21 offset is original T3(t9,space1) record@16;
// volume is the same record@0. cb3[196].xyz and fragment p316 retain their
// original shared coordinate system, whose engine-unit scale is not supplied.
qcm_EyelashSpatialResponse qcm_eyelash_c1_spatial_response(bool resolved, float4 volume_p9324, uint2 packed_p9329, float3 cb3_196_xyz, float3 fragment_p316, float3 unit_geometric_normal_p6415, float4 cb3_8, float record_p9306, float record_p9310) {
    qcm_EyelashSpatialResponse result = (qcm_EyelashSpatialResponse)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches;
    if (!resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_finite3(volume_p9324.xyz) || !qcm_eyelash_finite(volume_p9324.w) ||
        !(volume_p9324.w > 0.0) || !qcm_eyelash_finite3(cb3_196_xyz) ||
        !qcm_eyelash_finite3(fragment_p316) || !qcm_eyelash_finite3(unit_geometric_normal_p6415) ||
        !qcm_eyelash_finite3(cb3_8.xyz) || !qcm_eyelash_finite(cb3_8.w) ||
        !qcm_eyelash_finite(record_p9306) || !qcm_eyelash_finite(record_p9310)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    uint px = packed_p9329.x & 2097151u;
    uint py = ((packed_p9329.y << 11u) & 2095104u) | (packed_p9329.x >> 21u);
    uint pz = (packed_p9329.y >> 10u) & 2097151u;
    // Every21-bit integer is exactly representable by F32. These are original
    // bounded uint->float casts, not the unresolved bit-power fptosi primitive.
    precise float3 decoded = (float3(float(px), float(py), float(pz)) / 2097151.0) * 2.0 + ((float3)(-1.0));
    precise float3 center = volume_p9324.xyz + volume_p9324.w * decoded;
    precise float3 offset = (center - cb3_196_xyz) - fragment_p316;
    precise float p9368 = offset.y * offset.y + offset.x * offset.x;
    precise float p9370 = p9368 + offset.z * offset.z;
    precise float denominator = volume_p9324.w * 2.0;
    if (!qcm_eyelash_finite(p9370) || !(p9370 >= 0.0) ||
        !qcm_eyelash_finite(denominator) || denominator == 0.0) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p9375 = clamp(1.0 - sqrt(p9370) / denominator, 0.0, 1.0);
    precise float p9381 = clamp(cb3_8.x * p9375 + cb3_8.y, 0.0, 1.0);
    precise float p9387 = clamp(unit_geometric_normal_p6415.z * cb3_8.z + cb3_8.w, 0.0, 1.0);
    precise float p9388 = p9387 * p9381;
    result.p9389 = p9388 * record_p9306;
    result.p9390 = p9388 * record_p9310;
    result.status.supported = qcm_eyelash_finite(result.p9389) && qcm_eyelash_finite(result.p9390);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// Main %9414..9427 only, BEFORE the distinct variable affine/fptosi %9437.
// This recovers the parameter formula; it does NOT evaluate p9439 or claim its
// all-domain numeric lowering. Caller cannot substitute material h or power5.
qcm_EyelashLightingScalar qcm_eyelash_c1_frame_power_parameter(bool resolved, float2 coarse_derivatives_of_nv, float record_p9308, float cb3_7_y, float cb3_7_z) {
    qcm_EyelashLightingScalar result = (qcm_EyelashLightingScalar)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches;
    if (!resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_finite2(coarse_derivatives_of_nv) || !qcm_eyelash_finite(record_p9308) ||
        !qcm_eyelash_finite(cb3_7_y) || !qcm_eyelash_finite(cb3_7_z)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float p9418 = coarse_derivatives_of_nv.y * coarse_derivatives_of_nv.y +
        coarse_derivatives_of_nv.x * coarse_derivatives_of_nv.x;
    if (!qcm_eyelash_finite(p9418) || !(p9418 >= 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p9421 = clamp(max(sqrt(p9418), record_p9308), 0.0, 1.0);
    result.value = (cb3_7_z - cb3_7_y) * p9421 + cb3_7_y;
    result.status.supported = qcm_eyelash_finite(result.value);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// c1 main %9571..9593 and independent prep %4136..4158 have this source group.
// Calls must use THEIR OWN completed transmission and THEIR OWN dot/flags.
// Main completed %5144..5146; prep %3676..3678. These include real aux/decal
// replacement branches; bit22 clear does not license inventing their values.
qcm_EyelashLightingVector qcm_eyelash_c1_angular_transmission(bool resolved, uint actual_gpu_c8_y, float3 completed_transmission, float own_nv) {
    qcm_EyelashLightingVector result = (qcm_EyelashLightingVector)0;
    result.status.external_requirements = qcm_eyelash_external_aux_decal_wetness |
        qcm_eyelash_external_frame_branches;
    if (!resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_finite3(completed_transmission) || !qcm_eyelash_unit(own_nv)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    result.value = completed_transmission;
    if ((actual_gpu_c8_y & 0x00400000u) != 0u) {
        if (!all(completed_transmission > ((float3)(0.0)))) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        precise float inv = 1.0 / max(own_nv, asfloat(0x3a83126fu));
        result.value = max(exp2(log2(completed_transmission) * inv), ((float3)(0.0)));
    }
    result.status.supported = qcm_eyelash_finite3(result.value);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashMainQA {
    qcm_EyelashStatus status;
    float3 q_p9591;
    float a_p9555;
    float side_weight_p9547;
    float retain_p9554;
};

// Q/A can be closed independently of the unresolved frame-variable %9439 and
// of direct/probe radiance: their only lighting dependencies are own Nv and
// own view RGB energy. This does not default the later c1 radiance to zero.
qcm_EyelashMainQA qcm_eyelash_c1_main_qa_h0(qcm_EyelashLightingFrame frame, qcm_EyelashLightingMaterial material, qcm_EyelashViewEnergy view_energy, bool transmission_resolved, uint actual_gpu_c8_y, float3 completed_transmission_p5144) {
    qcm_EyelashMainQA result = (qcm_EyelashMainQA)0;
    qcm_EyelashLightingVector transmission = qcm_eyelash_c1_angular_transmission(transmission_resolved,
        actual_gpu_c8_y, completed_transmission_p5144, frame.nv_p6494);
    result.status.issues = frame.status.issues | material.status.issues |
        view_energy.energy.status.issues | transmission.status.issues;
    result.status.external_requirements = qcm_eyelash_external_aux_decal_wetness |
        qcm_eyelash_external_frame_branches | qcm_eyelash_external_accumulation_resolve;
    if (!frame.status.supported || !material.status.supported || !view_energy.energy.status.supported ||
        !transmission.status.supported) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite(material.p5724)) { result.status.issues |= qcm_eyelash_issue_domain; }
    if (result.status.issues != 0u) { return result; }
    result.q_p9591 = transmission.value;
    result.side_weight_p9547 = qcm_cached_power5(1.0 - frame.nv_p6494) * material.p5724;
    result.retain_p9554 = 1.0 - result.side_weight_p9547;
    result.a_p9555 = result.retain_p9554 * view_energy.energy.remainder;
    result.status.supported = qcm_eyelash_finite(result.a_p9555) &&
        qcm_eyelash_finite(result.side_weight_p9547) && qcm_eyelash_finite(result.retain_p9554);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// Prep own %4120..4125 and %4136..4158. No main A, main light, h=0 numeric
// kernel or main normal is substituted. Bit20-set prep is a distinct source
// bypass to unity first coverage and is outside this ordinary T operation.
qcm_EyelashLightingVector qcm_eyelash_c1_preparation_transmission(bool resolved, uint actual_gpu_c8_y, uint actual_gpu_c8_z, float3 own_completed_normal_p4120, float3 own_view_p547, float3 own_completed_transmission_p3676) {
    qcm_EyelashLightingVector result = (qcm_EyelashLightingVector)0;
    if (!resolved || ((actual_gpu_c8_z & 0x00100000u) != 0u)) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(own_completed_normal_p4120) || !qcm_eyelash_finite3(own_view_p547)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float p4124 = dot(own_completed_normal_p4120, own_view_p547);
    if (!qcm_eyelash_finite(p4124)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float own_nv = clamp(p4124, 0.0, 1.0);
    return qcm_eyelash_c1_angular_transmission(resolved, actual_gpu_c8_y,
        own_completed_transmission_p3676, own_nv);
}

// Main %9460..9570 and %9594..9620. h=+0 is required by the domain status.
// Returns the initial original spec/diff accumulators (already coverage-weighted),
// plus A for qcm_eyelash_c1_main_alpha. Later light/frame loops remain separate.
qcm_EyelashViewResponse qcm_eyelash_c1_view_response_h0(qcm_EyelashLightingFrame frame, qcm_EyelashLightingMaterial material, qcm_EyelashViewEnergy energy, qcm_EyelashViewResponseInputs inputs) {
    qcm_EyelashViewResponse result = (qcm_EyelashViewResponse)0;
    result.status.issues = frame.status.issues | material.status.issues | energy.energy.status.issues;
    result.status.external_requirements = frame.status.external_requirements |
        material.status.external_requirements | energy.energy.status.external_requirements |
        qcm_eyelash_external_frame_branches;
    if (!frame.status.supported || !material.status.supported || !energy.energy.status.supported ||
        !inputs.resolved || !inputs.frame_power_p9439_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(material.diffuse_p6717) || !qcm_eyelash_finite3(material.color_p5718) ||
        !qcm_eyelash_finite3(material.f0_p5712) || !qcm_eyelash_finite3(material.side_rgb_p2745) ||
        !qcm_eyelash_finite(material.p5724) || !qcm_eyelash_finite(material.p5725) ||
        !qcm_eyelash_finite(material.p5150) || !qcm_eyelash_finite3(inputs.record_p9313.xyz) ||
        !qcm_eyelash_finite(inputs.record_p9313.w) || !qcm_eyelash_finite3(inputs.record_p9318.xyz) ||
        !qcm_eyelash_finite(inputs.record_p9318.w) || !qcm_eyelash_finite(inputs.spatial_p9389) ||
        !qcm_eyelash_finite(inputs.spatial_p9390) || !qcm_eyelash_finite(inputs.cb3_7_x_p9440) ||
        !qcm_eyelash_finite(inputs.frame_power_p9439) || !qcm_eyelash_finite3(inputs.reflected_radiance_p9302) ||
        !qcm_eyelash_finite3(inputs.additive_p3875) || !qcm_eyelash_finite(inputs.coverage_p3882)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float nv = frame.nv_p6494;
    precise float r = frame.roughness_p6453;
    precise float t = nv * 0.5 + 0.5;
    precise float r2 = r * r;
    precise float approx_sqrt = qcm_eyelash_c1_bit_sqrt(t);
    precise float shape = max(asfloat(0x3f0ccccdu) - r * asfloat(0x3e4ccccdu),
        1.25 - r * asfloat(0x3fcccccdu));
    precise float numerator = (min(r2 * 4.0, 1.0) + approx_sqrt) * shape;
    precise float denominator = approx_sqrt + asfloat(0x3ccccccdu);
    precise float term = (numerator / denominator) * t;
    // The distinct %9437 variable chain is supplied above; only own %9481 and
    // material h=0 %9544 specialize to the c1 fixed5 cached profile.
    precise float fixed5 = qcm_cached_power5(1.0 - nv);
    precise float base = (1.0 - fixed5) * asfloat(0x3f866666u);
    precise float p9490 = (base + r2 * asfloat(0x3ec28f5cu)) + (term - base) * r;
    result.diffuse_shape_p9493 = (1.0 - p9490) * material.p5725 + p9490;
    result.extra_p9502 = 0.0;
    if (material.p5150 > 0.0) {
        precise float p9497 = nv * asfloat(0x3f630ea2u) + asfloat(0x3d090258u);
        result.extra_p9502 = (p9497 * nv + asfloat(0x3c98a28eu)) * material.p5150;
    }
    precise float luma = dot(material.color_p5718, qcm_eyelash_luma709());
    precise float3 ratio = ((float3)(1.0)); // Explicit original %9402..4 else branch.
    if (luma > asfloat(0x33ff8cf1u)) {
        ratio = clamp((1.0 / luma) * material.color_p5718, ((float3)(0.0)), ((float3)(1.0)));
    }
    precise float3 p9411 = (inputs.record_p9313.xyz - ratio) * inputs.record_p9313.w + ratio;
    precise float3 p9447 = inputs.cb3_7_x_p9440 * (((float3)(1.0)) - material.diffuse_p6717) + material.diffuse_p6717;
    precise float p9450 = inputs.spatial_p9389 * inputs.frame_power_p9439;
    precise float3 p9457 = (p9450 * p9411) * p9447 + inputs.additive_p3875;
    precise float3 p9509 = (inputs.record_p9318.xyz + ((float3)(-1.0))) * inputs.record_p9318.w + ((float3)(1.0));
    precise float3 p9513 = (inputs.spatial_p9390 + 1.0) * p9509;
    precise float3 p9522 = inputs.cb3_7_x_p9440 * (((float3)(1.0)) - p9513) + p9513;
    precise float3 p9526 = (inputs.cb3_7_x_p9440 * inputs.spatial_p9390) * p9509;
    // Keep the actual h=0 source arithmetic rather than dropping operands.
    precise float3 p9535 = (material.diffuse_p6717 - inputs.reflected_radiance_p9302) * 0.0 + inputs.reflected_radiance_p9302;
    result.side_weight_p9547 = fixed5 * material.p5724;
    precise float3 side_fill = (p9535 * material.side_rgb_p2745) * result.side_weight_p9547;
    result.retain_p9554 = 1.0 - result.side_weight_p9547;
    result.a_p9555 = result.retain_p9554 * energy.energy.remainder;
    precise float3 p9559 = ((float3)(result.extra_p9502)) + result.diffuse_shape_p9493 * p9522;
    precise float3 p9565 = (p9559 * material.diffuse_p6717) * result.a_p9555;
    precise float3 p9568 = p9565 + p9526;
    precise float3 p9595 = (inputs.reflected_radiance_p9302 * energy.energy.rgb) * result.retain_p9554;
    precise float3 p9600 = p9595 + side_fill;
    precise float3 p9606 = energy.multiscatter_p6778 * material.f0_p5712 + ((float3)(1.0));
    result.specular_p9634 = (p9457 + p9600 * p9606) * inputs.coverage_p3882;
    result.diffuse_p9637 = p9568 * inputs.coverage_p3882;
    result.status.supported = qcm_eyelash_finite3(result.specular_p9634) &&
        qcm_eyelash_finite3(result.diffuse_p9637) && qcm_eyelash_finite(result.a_p9555) &&
        qcm_eyelash_finite(result.diffuse_shape_p9493) && qcm_eyelash_finite(result.extra_p9502);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashLightGeometry {
    qcm_EyelashStatus status;
    float effective_smoothness;
    float raw_nl;
    float vh;
    float diffuse_abs_nh;
    float specular_nh_squared;
    float micro_magnitude;
    // Extra branch uses the original, separate light vector; not repaired to
    // the representative finite-angle specular vector.
    float3 extra_light_vector;
    // Directional width term / local %13898; distinct source expressions.
    float local_width_p13898;
    float local_axis_squared_p12782;
};

struct qcm_EyelashDirectionalGeometryInputs {
    bool resolved;
    float3 light_p9653;
    float threshold_p9673;
    float abs_width_p9674;
    float smoothness_scale_p9680;
};
qcm_EyelashDirectionalGeometryInputs qcm_EyelashDirectionalGeometryInputs_make(bool resolved, float3 light_p9653, float threshold_p9673, float abs_width_p9674, float smoothness_scale_p9680) { qcm_EyelashDirectionalGeometryInputs result_struct = {resolved, light_p9653, threshold_p9673, abs_width_p9674, smoothness_scale_p9680}; return result_struct; }

// Main %12173..12195 and %12259..12310. No pre-normalization of light_p9653.
// Branch selects R when dot(L,R)>threshold; else L*threshold plus a normalized
// L x (R x L) times abs_width. A parallel/degenerate branch is unsupported,
// never repaired by inventing an axis or replacing it with a point light.
qcm_EyelashLightGeometry qcm_eyelash_c1_directional_geometry(qcm_EyelashLightingFrame frame, qcm_EyelashLightingMaterial material, qcm_EyelashDirectionalGeometryInputs inputs) {
    qcm_EyelashLightGeometry result = (qcm_EyelashLightGeometry)0;
    result.status.issues = frame.status.issues | material.status.issues;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches;
    if (!frame.status.supported || !material.status.supported || !inputs.resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(inputs.light_p9653) || !qcm_eyelash_finite(inputs.threshold_p9673) ||
        !qcm_eyelash_finite(inputs.abs_width_p9674) || !qcm_eyelash_finite(inputs.smoothness_scale_p9680) ||
        !qcm_eyelash_finite(material.p5722)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    precise float micro_input = 1.0 - material.p5722;
    precise float3 ordinary_h_input = inputs.light_p9653 - frame.incident_p887;
    if (!qcm_eyelash_c1_nonnegative_word_domain(micro_input) ||
        !qcm_eyelash_c1_positive_length(ordinary_h_input)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    result.effective_smoothness = inputs.smoothness_scale_p9680 * (1.0 - frame.roughness_p6453);
    precise float3 h = qcm_eyelash_c1_source_normalize(ordinary_h_input);
    result.vh = dot(frame.view_p888, h);
    result.raw_nl = dot(inputs.light_p9653, frame.normal_p5715);
    result.diffuse_abs_nh = abs(dot(frame.normal_p5715, h));
    result.extra_light_vector = inputs.light_p9653;
    precise float nl = clamp(result.raw_nl, 0.0, 1.0);
    precise float p12190 = (nl * nl) * qcm_eyelash_c1_bit_rcp(micro_input);
    result.micro_magnitude = clamp(p12190, 0.0, 1.0) * nl;
    precise float3 representative = frame.reflection_p6500;
    if (!(dot(inputs.light_p9653, frame.reflection_p6500) > inputs.threshold_p9673)) {
        // Cross products expanded to preserve the original multiply/sub groups.
        precise float p12267 = inputs.light_p9653.z * frame.reflection_p6500.y - inputs.light_p9653.y * frame.reflection_p6500.z;
        precise float p12270 = inputs.light_p9653.x * frame.reflection_p6500.z - inputs.light_p9653.z * frame.reflection_p6500.x;
        precise float p12273 = inputs.light_p9653.y * frame.reflection_p6500.x - inputs.light_p9653.x * frame.reflection_p6500.y;
        precise float3 transverse = float3(p12273 * inputs.light_p9653.y - p12270 * inputs.light_p9653.z, p12267 * inputs.light_p9653.z - p12273 * inputs.light_p9653.x, p12270 * inputs.light_p9653.x - p12267 * inputs.light_p9653.y);
        if (!qcm_eyelash_c1_positive_length(transverse)) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        precise float p12285 = rsqrt(dot(transverse, transverse)) * inputs.abs_width_p9674;
        representative = p12285 * transverse + inputs.threshold_p9673 * inputs.light_p9653;
    }
    precise float3 spec_h_input = representative - frame.incident_p887;
    if (!qcm_eyelash_c1_positive_length(spec_h_input)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float3 normalized_n = qcm_eyelash_c1_source_normalize(frame.normal_p5715);
    precise float p12309 = dot(normalized_n, qcm_eyelash_c1_source_normalize(spec_h_input));
    result.specular_nh_squared = p12309 * p12309;
    result.status.supported = qcm_eyelash_finite(result.effective_smoothness) &&
        qcm_eyelash_finite(result.vh) && qcm_eyelash_finite(result.raw_nl) &&
        qcm_eyelash_finite(result.diffuse_abs_nh) && qcm_eyelash_finite(result.micro_magnitude) &&
        qcm_eyelash_finite(result.specular_nh_squared);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashLocalGeometryInputs {
    bool resolved;
    // Actual completed source vectors, in their ORIGINAL common coordinate
    // system. Names/units beyond SSA are not established by this pure library.
    float3 p12676;
    float3 p12682;
    float3 fragment_p316;
    float p12658;
    float p12680;
    float smoothness_scale_p12668;
};
qcm_EyelashLocalGeometryInputs qcm_EyelashLocalGeometryInputs_make(bool resolved, float3 p12676, float3 p12682, float3 fragment_p316, float p12658, float p12680, float smoothness_scale_p12668) { qcm_EyelashLocalGeometryInputs result_struct = {resolved, p12676, p12682, fragment_p316, p12658, p12680, smoothness_scale_p12668}; return result_struct; }

// Main %12782..12809 and %13700..13935. The supported finite domain requires p12782>0,
// p12680>0 and each native division/normalization valid. Native clipping and
// smooth polynomial are reproduced; no ordinal/axis/shape semantics are guessed.
qcm_EyelashLightGeometry qcm_eyelash_c1_local_geometry(qcm_EyelashLightingFrame frame, qcm_EyelashLightingMaterial material, qcm_EyelashLocalGeometryInputs inputs) {
    qcm_EyelashLightGeometry result = (qcm_EyelashLightGeometry)0;
    result.status.issues = frame.status.issues | material.status.issues;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches;
    if (!frame.status.supported || !material.status.supported || !inputs.resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(inputs.p12676) || !qcm_eyelash_finite3(inputs.p12682) ||
        !qcm_eyelash_finite3(inputs.fragment_p316) ||
        !qcm_eyelash_finite(inputs.p12658) || !qcm_eyelash_finite(inputs.p12680) ||
        !(inputs.p12680 > 0.0) ||
        !qcm_eyelash_finite(inputs.smoothness_scale_p12668) || !qcm_eyelash_finite(material.p5722)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    precise float micro_input = 1.0 - material.p5722;
    if (!qcm_eyelash_c1_nonnegative_word_domain(micro_input)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float p12782 = dot(inputs.p12676, inputs.p12676);
    precise float3 p12783 = inputs.fragment_p316 - inputs.p12682;
    precise float3 p13138 = inputs.p12682 - inputs.fragment_p316;
    if (!qcm_eyelash_finite(p12782) || !(p12782 > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.local_axis_squared_p12782 = p12782;
    precise float p12787 = dot(p12783, inputs.p12676) / p12782;
    precise float p12789 = min(max(p12787, -1.0), 1.0);
    precise float3 p12793 = p12789 * inputs.p12676 + inputs.p12682;
    precise float3 p12796 = p12793 - inputs.fragment_p316;
    precise float p12799 = dot(p12796, p12796);
    if (!qcm_eyelash_finite(p12799) || !(p12799 > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float3 p12807 = (1.0 / sqrt(p12799)) * p12796;
    result.effective_smoothness = inputs.smoothness_scale_p12668 * (1.0 - frame.roughness_p6453);
    precise float p13700 = dot(frame.normal_p5715, p12807);
    precise float p13703 = clamp(-p13700, 0.0, 1.0) + 1.0;
    precise float3 p13707 = p13703 * p12807 + frame.normal_p5715;
    precise float p13710 = dot(p12807, p12796);
    precise float p13711 = dot(p12807, p13707);
    if (!qcm_eyelash_finite(p13711) || p13711 == 0.0) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13713 = (1.0 / p13711) * p13710;
    precise float3 p13717 = p13713 * p13707 + p12783;
    precise float p13721 = dot(p13717, inputs.p12676) / p12782;
    precise float p13723 = min(max(p13721, -1.0), 1.0);
    precise float3 p13727 = p13723 * inputs.p12676 + p13138;
    precise float p13730 = dot(p13727, p13727);
    if (!qcm_eyelash_finite(p13730) || !(p13730 > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13731 = sqrt(p13730); // Source genuine Sqrt here, not the bit approximation.
    precise float3 p13733 = (1.0 / p13731) * p13727;
    precise float p13736 = p13731 + inputs.p12658;
    if (!qcm_eyelash_finite(p13736) || p13736 == 0.0 ||
        !qcm_eyelash_c1_positive_length(p13733 - frame.incident_p887) ||
        !qcm_eyelash_c1_positive_length(p12807 - frame.incident_p887)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13737 = 1.0 / p13736;
    result.vh = dot(frame.view_p888, qcm_eyelash_c1_source_normalize(p13733 - frame.incident_p887));
    result.raw_nl = dot(p13733, frame.normal_p5715);
    precise float p13748 = p13737 * inputs.p12680;
    precise float p13758 = result.raw_nl;
    if (result.raw_nl < p13748) {
        if (p13748 == 0.0 || !qcm_eyelash_finite(p13748)) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        precise float p13753 = max(result.raw_nl, -p13748) + p13748;
        p13758 = (p13753 * p13753) / (p13748 * 4.0);
    }
    precise float p13760 = (p13748 * p13748) * p13758;
    precise float p13771 = 1.0; // Explicit source p12782<.1 branch, not a missing-data default.
    if (!(p12782 < asfloat(0x3dcccccdu))) {
        precise float p13765 = select(p13748 > 1.0, 1.0 / inputs.p12680, p13737);
        precise float p13768 = (p13765 * p13765) * p12782 + 1.0;
        if (!qcm_eyelash_finite(p13768) || !(p13768 > 0.0)) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        p13771 = rsqrt(p13768);
    }
    precise float p13772 = p13760 * p13771;
    precise float nl = clamp(result.raw_nl, 0.0, 1.0);
    precise float p13779 = (nl * nl) * qcm_eyelash_c1_bit_rcp(micro_input);
    result.micro_magnitude = p13772 * clamp(p13779, 0.0, 1.0);
    result.diffuse_abs_nh = abs(dot(frame.normal_p5715,
        qcm_eyelash_c1_source_normalize(p12807 - frame.incident_p887)));
    result.extra_light_vector = p12807;
    precise float q = 1.0 - result.effective_smoothness;
    precise float p13856 = max(q, asfloat(0x3cf5c28fu));
    precise float p13857 = p13856 * p13856;
    precise float p13858 = dot(inputs.p12676, frame.reflection_p6500);
    precise float p13859 = dot(inputs.p12676, p13138);
    precise float p13860 = dot(frame.reflection_p6500, p13138);
    precise float p13862 = p12782 - p13858 * p13858;
    if (!qcm_eyelash_finite(p13862) || p13862 == 0.0) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13865 = (p13860 * p13858 - p13859) / p13862;
    precise float p13867 = min(max(p13865, -1.5), 1.5);
    precise float p13869 = (p13867 * p13867) * asfloat(0x3e17b41cu);
    precise float p13871 = p13867 - p13869 * p13867;
    precise float3 p13876 = (inputs.p12682 - inputs.fragment_p316) + p13871 * inputs.p12676;
    precise float p13881 = dot(p13876, frame.reflection_p6500);
    precise float3 p13885 = p13881 * frame.reflection_p6500 - p13876;
    precise float p13888 = dot(p13885, p13885);
    precise float p13894 = dot(p13876, p13876);
    if (!qcm_eyelash_c1_nonnegative_word_domain(p13888) ||
        !qcm_eyelash_c1_nonnegative_word_domain(p13894)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13893 = qcm_eyelash_c1_bit_rsqrt(p13888) * inputs.p12680;
    result.local_width_p13898 = qcm_eyelash_c1_bit_rsqrt(p13894);
    precise float p13901 = clamp((p13857 + asfloat(0xba6bedfau)) * 50.0, 0.0, 1.0);
    precise float p13903 = p13893 * p13893 + 0.125;
    if (!qcm_eyelash_finite(p13903) || !(p13903 > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13905 = p13893 * rsqrt(p13903);
    precise float p13906 = min(p13893, 1.0);
    precise float p13909 = (p13905 - p13906) * p13901 + p13906;
    precise float3 p13913 = p13909 * p13885 + p13876;
    if (!qcm_eyelash_c1_positive_length(p13913)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float3 p13921 = qcm_eyelash_c1_source_normalize(p13913) - frame.incident_p887;
    if (!qcm_eyelash_c1_positive_length(p13921)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p13934 = dot(qcm_eyelash_c1_source_normalize(frame.normal_p5715),
        qcm_eyelash_c1_source_normalize(p13921));
    result.specular_nh_squared = p13934 * p13934;
    result.status.supported = qcm_eyelash_finite(result.effective_smoothness) &&
        qcm_eyelash_finite(result.vh) && qcm_eyelash_finite(result.raw_nl) &&
        qcm_eyelash_finite(result.diffuse_abs_nh) && qcm_eyelash_finite(result.micro_magnitude) &&
        qcm_eyelash_finite(result.specular_nh_squared) && qcm_eyelash_finite(result.local_width_p13898);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// Independently repeated c1 diffuse groups %12196..12258 / %13793..13855.
// rawNL goes into power5 WITHOUT SAT; abs(rawNV) subtracts exact .999989986.
qcm_EyelashLightingScalar qcm_eyelash_c1_direct_diffuse_shape(qcm_EyelashLightingFrame frame, qcm_EyelashLightingMaterial material, qcm_EyelashLightGeometry geometry) {
    qcm_EyelashLightingScalar result = (qcm_EyelashLightingScalar)0;
    result.status.issues = frame.status.issues | material.status.issues | geometry.status.issues;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting;
    if (!frame.status.supported || !material.status.supported || !geometry.status.supported) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite(material.p5725) || !qcm_eyelash_finite(material.p5150)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float q = 1.0 - geometry.effective_smoothness;
    precise float q2 = q * q;
    precise float shape = max(asfloat(0x3f0ccccdu) - q * asfloat(0x3e4ccccdu),
        1.25 - q * asfloat(0x3fcccccdu));
    precise float denominator = geometry.diffuse_abs_nh + asfloat(0x3ccccccdu);
    if (!qcm_eyelash_finite(denominator) || denominator == 0.0) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float quotient = ((min(q2 * 4.0, 1.0) + geometry.diffuse_abs_nh) * shape) / denominator;
    precise float term = (geometry.vh * geometry.vh) * quotient;
    precise float fixed_l = qcm_cached_power5(1.0 - geometry.raw_nl);
    precise float fixed_v = qcm_cached_power5(asfloat(0x3f7fff58u) - abs(frame.raw_nv_p6493));
    precise float base_l = (1.0 - fixed_l) * asfloat(0x3f866666u);
    precise float base = base_l * (1.0 - fixed_v);
    precise float p12235 = (base + q2 * asfloat(0x3ec28f5cu)) + (term - base) * q;
    result.value = (1.0 - p12235) * material.p5725 + p12235;
    if (material.p5150 > 0.0) {
        precise float3 extra_input = geometry.extra_light_vector + frame.reflection_p6500;
        if (!qcm_eyelash_c1_positive_length(extra_input)) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        precise float extra_dot = dot(frame.normal_p5715, qcm_eyelash_c1_source_normalize(extra_input));
        precise float extra_d = 1.0 - (extra_dot * extra_dot) * asfloat(0x3f7ded29u);
        precise float extra_denominator = extra_d * extra_d;
        if (!qcm_eyelash_finite(extra_denominator) || extra_denominator == 0.0) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        precise float extra = (asfloat(0x3b04b5ddu) / extra_denominator) * material.p5150;
        result.value = extra + result.value;
    }
    result.status.supported = qcm_eyelash_finite(result.value);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashSpecularDistribution {
    qcm_EyelashStatus status;
    float alpha_fourth;
    float value;
};

// c1 %12311..12340/%12479..12494 and %13936..13963/%14134..14149.
// Both original normalization branches remain explicit. p6412 is an already
// completed frame result; original cb3[724].x is an integer flag, not a material
// knob. Source float min-normal and 1.19e-7 denominators are NOT interchangeable.
qcm_EyelashSpecularDistribution qcm_eyelash_c1_specular_distribution(qcm_EyelashLightingFrame frame, qcm_EyelashLightGeometry geometry, bool flags_and_scale_resolved, float p6412, uint cb3_724_x) {
    qcm_EyelashSpecularDistribution result = (qcm_EyelashSpecularDistribution)0;
    result.status.issues = frame.status.issues | geometry.status.issues;
    result.status.external_requirements = qcm_eyelash_external_frame_branches;
    if (!frame.status.supported || !geometry.status.supported || !flags_and_scale_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite(p6412)) { result.status.issues |= qcm_eyelash_issue_domain; }
    if (result.status.issues != 0u) { return result; }
    precise float alpha = max(1.0 - geometry.effective_smoothness, asfloat(0x3cf5c28fu));
    precise float alpha2 = alpha * alpha;
    result.alpha_fourth = alpha2 * alpha2;
    precise float nh2 = geometry.specular_nh_squared;
    precise float d = result.alpha_fourth * nh2 + (1.0 - nh2);
    precise float d2 = d * d;
    precise float one_minus = 1.0 - result.alpha_fourth;
    precise float nv2 = frame.nv_p6494 * frame.nv_p6494;
    precise float abs_nl = abs(geometry.raw_nl);
    precise float nl2 = abs_nl * abs_nl;
    precise float sqrt_v_input = nv2 * one_minus + result.alpha_fourth;
    precise float sqrt_l_input = nl2 * one_minus + result.alpha_fourth;
    if (!qcm_eyelash_c1_nonnegative_word_domain(sqrt_v_input) ||
        !qcm_eyelash_c1_nonnegative_word_domain(sqrt_l_input) || !qcm_eyelash_finite(d2)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float visibility_sum = qcm_eyelash_c1_bit_sqrt(sqrt_v_input) * abs_nl +
        qcm_eyelash_c1_bit_sqrt(sqrt_l_input) * frame.nv_p6494;
    precise float twice_visibility = visibility_sum * 2.0;
    if ((p6412 != 1.0) && (cb3_724_x != 0u)) {
        if (d2 == 0.0) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        precise float inv_d2 = 1.0 / d2;
        precise float inv_visibility = 1.0 / max(twice_visibility, asfloat(0x33ff8cf1u));
        result.value = ((result.alpha_fourth * p6412) * inv_d2) * inv_visibility;
    } else {
        precise float denominator = max(twice_visibility * d2, asfloat(0x00800000u));
        result.value = (1.0 / denominator) * result.alpha_fourth;
    }
    result.status.supported = qcm_eyelash_finite(result.value) && qcm_eyelash_finite(result.alpha_fourth);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// Caller supplies the exact width term from one of the TWO original groups:
// directional: p9672 * float(0x3ec074eb);
// local: (p12680 * float(0x3ec074eb)) * p13898.
// The width multiplications are intentionally available as separate functions.
float qcm_eyelash_c1_directional_width_term(float p9672) {
    return p9672 * asfloat(0x3ec074ebu);
}

float qcm_eyelash_c1_local_width_term(float p12680, float p13898) {
    return (p12680 * asfloat(0x3ec074ebu)) * p13898;
}

qcm_EyelashLightingScalar qcm_eyelash_c1_specular_magnitude(qcm_EyelashSpecularDistribution distribution, bool width_term_resolved, float native_width_term) {
    qcm_EyelashLightingScalar result = (qcm_EyelashLightingScalar)0;
    result.status = distribution.status;
    result.status.supported = false;
    if (!distribution.status.supported || !width_term_resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_finite(native_width_term)) { result.status.issues |= qcm_eyelash_issue_domain; }
    if (result.status.issues != 0u) { return result; }
    precise float rough_power = qcm_cached_power07489(distribution.alpha_fourth); // No SAT in c1.
    precise float denominator = rough_power + native_width_term;
    if (!qcm_eyelash_c1_nonnegative_word_domain(denominator)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float approx_rcp = qcm_eyelash_c1_bit_rcp(denominator);
    result.value = (rough_power * approx_rcp) * distribution.value;
    result.status.supported = qcm_eyelash_finite(result.value);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// c1 own %12508..12526 / %14164..14182. The cached coefficient is 3.4 in
// THIS PS, not a substitution of generic Schlick5 or PS7af material lighting.
qcm_EyelashLightingVector qcm_eyelash_c1_fresnel(qcm_EyelashLightingMaterial material, qcm_EyelashLightGeometry geometry, bool film_sample_resolved, float3 sampled_film_at_abs_vh) {
    qcm_EyelashLightingVector result = (qcm_EyelashLightingVector)0;
    result.status.issues = material.status.issues | geometry.status.issues;
    result.status.external_requirements = qcm_eyelash_external_sampling;
    if (!material.status.supported || !geometry.status.supported ||
        ((material.p5723 > 0.0) && !film_sample_resolved)) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(material.f0_p5712) || !qcm_eyelash_finite(material.p5723) ||
        ((material.p5723 > 0.0) && !qcm_eyelash_finite3(sampled_film_at_abs_vh))) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float3 one_minus = ((float3)(1.0)) - material.f0_p5712;
    precise float f = qcm_cached_fresnel3p4(1.0 - abs(geometry.vh));
    result.value = f * one_minus + material.f0_p5712;
    if (material.p5723 > 0.0) {
        precise float3 correction = ((material.f0_p5712 * 4.0) * one_minus) *
            (sampled_film_at_abs_vh + ((float3)(-0.5)));
        result.value = clamp(correction + result.value, ((float3)(0.0)), ((float3)(1.0)));
    }
    result.status.supported = qcm_eyelash_finite3(result.value);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashLightRadianceInputs {
    bool resolved;
    // Directional p9669..9671 / p12170..12172; local p13696..13698 /
    // p12828..12830. Keep both factors and THEIR ORIGINAL source ordering.
    float3 radiance;
    float3 visibility;
    float coverage_p3882;
};
qcm_EyelashLightRadianceInputs qcm_EyelashLightRadianceInputs_make(bool resolved, float3 radiance, float3 visibility, float coverage_p3882) { qcm_EyelashLightRadianceInputs result_struct = {resolved, radiance, visibility, coverage_p3882}; return result_struct; }

struct qcm_EyelashLightResponse {
    qcm_EyelashStatus status;
    float side_weight;
    float retain;
    float3 specular_contribution;
    float3 diffuse_contribution;
};

qcm_EyelashStatus qcm_eyelash_c1_light_response_status(qcm_EyelashLightingMaterial material, qcm_EyelashLightGeometry geometry, qcm_EyelashLightingScalar diffuse_shape, qcm_EyelashLightingScalar specular_magnitude, qcm_EyelashLightingVector fresnel, qcm_EyelashLightingEnergy light_energy, qcm_EyelashViewEnergy view_energy, qcm_EyelashLightRadianceInputs inputs) {
    qcm_EyelashStatus status = (qcm_EyelashStatus)0;
    status.external_requirements = qcm_eyelash_external_sampling | qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches;
    status.issues = material.status.issues | geometry.status.issues | diffuse_shape.status.issues |
        specular_magnitude.status.issues | fresnel.status.issues | light_energy.status.issues |
        view_energy.energy.status.issues;
    if (!material.status.supported || !geometry.status.supported || !diffuse_shape.status.supported ||
        !specular_magnitude.status.supported || !fresnel.status.supported || !light_energy.status.supported ||
        !view_energy.energy.status.supported || !inputs.resolved) {
        status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite(material.p5724) || !qcm_eyelash_finite3(material.side_rgb_p2745) ||
        !qcm_eyelash_finite3(material.f0_p5712) || !qcm_eyelash_finite(view_energy.multiscatter_p6778) ||
        !qcm_eyelash_finite3(inputs.radiance) || !qcm_eyelash_finite3(inputs.visibility) ||
        !qcm_eyelash_finite(inputs.coverage_p3882)) {
        status.issues |= qcm_eyelash_issue_domain;
    }
    status.supported = status.issues == 0u;
    return status;
}

// c1 directional %12411..12478. Native min32255 is BEFORE coverage;
// this function returns increments for the original prior accumulators.
qcm_EyelashLightResponse qcm_eyelash_c1_directional_response_h0(qcm_EyelashLightingMaterial material, qcm_EyelashLightGeometry geometry, qcm_EyelashLightingScalar diffuse_shape, qcm_EyelashLightingScalar specular_magnitude, qcm_EyelashLightingVector fresnel, qcm_EyelashLightingEnergy light_energy, qcm_EyelashViewEnergy view_energy, qcm_EyelashLightRadianceInputs inputs) {
    qcm_EyelashLightResponse result = (qcm_EyelashLightResponse)0;
    result.status = qcm_eyelash_c1_light_response_status(material, geometry, diffuse_shape,
        specular_magnitude, fresnel, light_energy, view_energy, inputs);
    if (!result.status.supported) { return result; }
    result.status.supported = false;
    result.side_weight = qcm_cached_power5(1.0 - geometry.vh) * material.p5724;
    precise float3 side_fill = result.side_weight * material.side_rgb_p2745;
    result.retain = 1.0 - result.side_weight;
    precise float p12428 = specular_magnitude.value * result.retain;
    precise float3 single = p12428 * fresnel.value;
    precise float3 multi = (view_energy.multiscatter_p6778 * material.f0_p5712) * single;
    precise float3 specular_coefficient = (single + side_fill) + multi;
    precise float3 incident = inputs.radiance * inputs.visibility;
    precise float diffuse_magnitude = (light_energy.remainder * geometry.micro_magnitude) * result.retain;
    precise float3 diffuse = (diffuse_shape.value * incident) * diffuse_magnitude;
    precise float3 specular = (geometry.micro_magnitude * incident) * specular_coefficient;
    result.diffuse_contribution = min(diffuse, ((float3)(32255.0))) * inputs.coverage_p3882;
    result.specular_contribution = min(specular, ((float3)(32255.0))) * inputs.coverage_p3882;
    result.status.supported = qcm_eyelash_finite3(result.diffuse_contribution) &&
        qcm_eyelash_finite3(result.specular_contribution) && qcm_eyelash_finite(result.side_weight);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// c1 local %14034..14125. Diff/spec geometric caps precede incident RGB, unlike
// directional response. radius/axis_squared are exact p12680/p12782, not guessed
// engine-unit shape values. Domain requires radius>0 and axis_squared>0.
qcm_EyelashLightResponse qcm_eyelash_c1_local_response_h0(qcm_EyelashLightingMaterial material, qcm_EyelashLightGeometry geometry, qcm_EyelashLightingScalar diffuse_shape, qcm_EyelashLightingScalar specular_magnitude, qcm_EyelashLightingVector fresnel, qcm_EyelashLightingEnergy light_energy, qcm_EyelashViewEnergy view_energy, qcm_EyelashLightRadianceInputs inputs, float native_p12680, float native_p12782) {
    qcm_EyelashLightResponse result = (qcm_EyelashLightResponse)0;
    result.status = qcm_eyelash_c1_light_response_status(material, geometry, diffuse_shape,
        specular_magnitude, fresnel, light_energy, view_energy, inputs);
    if (!qcm_eyelash_finite(native_p12680) || !qcm_eyelash_finite(native_p12782) ||
        !(native_p12680 > 0.0) || !(native_p12782 > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        result.status.supported = false;
    }
    if (!result.status.supported) { return result; }
    result.status.supported = false;
    result.side_weight = qcm_cached_power5(1.0 - geometry.vh) * material.p5724;
    precise float3 side_fill = result.side_weight * material.side_rgb_p2745;
    result.retain = 1.0 - result.side_weight;
    precise float3 p14051 = result.retain * fresnel.value;
    precise float diffuse_magnitude = (light_energy.remainder * geometry.micro_magnitude) * result.retain;
    precise float diffuse_raw = diffuse_magnitude * diffuse_shape.value;
    precise float3 single = p14051 * specular_magnitude.value;
    precise float3 multi = (view_energy.multiscatter_p6778 * material.f0_p5712) * single;
    precise float3 specular_raw = ((single + side_fill) + multi) * geometry.micro_magnitude;
    precise float cap_denominator = sqrt(native_p12782) + native_p12680;
    if (!qcm_eyelash_finite(cap_denominator) || cap_denominator == 0.0) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float cap = native_p12680 / cap_denominator;
    precise float diffuse_limited = min(diffuse_raw, cap);
    precise float3 specular_limit = clamp(p14051 + side_fill, ((float3)(0.0)), ((float3)(1.0))) * cap;
    precise float3 specular_limited = ((float3)(min(0.0, cap))) + min(specular_raw, specular_limit);
    precise float3 incident = inputs.radiance * inputs.visibility;
    precise float3 diffuse = diffuse_limited * incident;
    precise float3 specular = specular_limited * incident;
    result.diffuse_contribution = min(diffuse, ((float3)(32255.0))) * inputs.coverage_p3882;
    result.specular_contribution = min(specular, ((float3)(32255.0))) * inputs.coverage_p3882;
    result.status.supported = qcm_eyelash_finite3(result.diffuse_contribution) &&
        qcm_eyelash_finite3(result.specular_contribution) && qcm_eyelash_finite(result.side_weight);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashPostLightTint {
    qcm_EyelashStatus status;
    float3 specular_p14867;
    float3 diffuse_p14908;
};

struct qcm_EyelashIndirectInputs {
    bool resolved;
    // Original PS signature: p95=SELFVIS1, p280=normalized SELFVIS0 (including
    // its signed-face branch), p99=HIGHLIGHT_DIR_VIS, p262/103/104=IRRADZ with
    // abs on R only. Renderer must provide actual vertex/probe outputs.
    float selfvis_p95;
    float3 selfvis_direction_p280;
    float3 highlight_p99;
    float3 irradz_p262;
    float3 unit_geometric_normal_p6415;
    float cb3_30_x;
    uint cb3_30_w;
    float p6412;
    uint cb3_724_x;
    float cb3_724_w;
    uint actual_p3978;
};
qcm_EyelashIndirectInputs qcm_EyelashIndirectInputs_make(bool resolved, float selfvis_p95, float3 selfvis_direction_p280, float3 highlight_p99, float3 irradz_p262, float3 unit_geometric_normal_p6415, float cb3_30_x, uint cb3_30_w, float p6412, uint cb3_724_x, float cb3_724_w, uint actual_p3978) { qcm_EyelashIndirectInputs result_struct = {resolved, selfvis_p95, selfvis_direction_p280, highlight_p99, irradz_p262, unit_geometric_normal_p6415, cb3_30_x, cb3_30_w, p6412, cb3_724_x, cb3_724_w, actual_p3978}; return result_struct; }

struct qcm_EyelashIndirectResponse {
    qcm_EyelashStatus status;
    float3 diffuse_p6717;
    float3 fallback_reflection_p6731;
    float3 f0_p5712_and_p6492;
};

// c1 %6455..6481, %6503..6719 and %6728..6731. This response is processed
// indirect lighting, NOT the local material's base color/diffuse albedo. The
// later view response uses it; final tint still uses actual color_p5718.
qcm_EyelashIndirectResponse qcm_eyelash_c1_indirect_response(qcm_EyelashLightingFrame frame, bool completed_inputs_resolved, float3 completed_f0_p5712, float3 completed_color_p5718, float p5722, qcm_EyelashIndirectInputs inputs) {
    qcm_EyelashIndirectResponse result = (qcm_EyelashIndirectResponse)0;
    result.status.issues = frame.status.issues;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches | qcm_eyelash_external_instance_rgb_normal;
    if (!frame.status.supported || !completed_inputs_resolved || !inputs.resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(completed_f0_p5712) || !qcm_eyelash_finite3(completed_color_p5718) ||
        !qcm_eyelash_finite(p5722) || !qcm_eyelash_finite(inputs.selfvis_p95) ||
        !qcm_eyelash_finite3(inputs.selfvis_direction_p280) || !qcm_eyelash_finite3(inputs.highlight_p99) ||
        !qcm_eyelash_finite3(inputs.irradz_p262) || !qcm_eyelash_finite3(inputs.unit_geometric_normal_p6415) ||
        !qcm_eyelash_finite(inputs.cb3_30_x) || !qcm_eyelash_finite(inputs.p6412) ||
        !qcm_eyelash_finite(inputs.cb3_724_w)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    precise float3 ng = inputs.unit_geometric_normal_p6415;
    precise float3 n = frame.normal_p5715;
    precise float3 reflection = frame.reflection_p6500;
    precise float3 p6455 = inputs.selfvis_direction_p280 * inputs.selfvis_p95;
    precise float p6460 = min(1.0, clamp(dot(p6455, ng), 0.0, 1.0));
    precise float p6461 = dot(ng, p6455);
    precise float p6464 = inputs.selfvis_p95 * 4.0 - p6461 * 3.0;
    precise float p6466 = (p6461 - inputs.selfvis_p95) * 6.0;
    precise float3 p6473 = p6455 - p6461 * ng;
    precise float3 p6479 = p6466 * ng + p6473 * 1.5;
    precise float p6503 = dot(ng, p6479);
    precise float p6504 = min(p5722, p6460);
    precise float p6551 = p6464;
    precise float3 p6552 = p6479;
    if (p5722 < p6460) {
        precise float p6507 = p6503 * asfloat(0x3f2aaaabu);
        precise float3 p6516 = (p6479 - p6503 * ng) * asfloat(0x3f2aaaabu);
        precise float p6518 = p6464 + (p5722 - p6460);
        precise float p6520 = p6503 + p6518 * 2.0;
        precise float p6521 = p6518 + p6507;
        precise float3 p6523 = p6521 * ng + p6516;
        precise float p6528 = dot(ng, p6523);
        p6551 = p6520 * 2.0 - p6528 * 3.0;
        precise float p6534 = p6528 * 6.0 - p6520 * 3.0;
        p6552 = p6534 * ng + (p6523 - p6528 * ng) * 1.5;
    }
    bool global_branch = (inputs.actual_p3978 & 1u) != 0u;
    precise float3 f0 = completed_f0_p5712;
    if (global_branch) { f0.z = 0.0; }
    result.f0_p5712_and_p6492 = f0;
    precise float p6555 = dot(p6552, ng);
    precise float p6556 = p6551 * 0.5;
    precise float p6558 = p6555 * asfloat(0x3e371555u) + p6556;
    precise float p6560 = p6555 * asfloat(0x3d838000u) + p6556;
    precise float3 p6564 = p6552 * asfloat(0x3ed8eaabu);
    precise float3 p6567 = p6560 * ng + p6564;
    precise float3 p6573 = max(completed_color_p5718, f0);
    precise float p6578 = clamp(dot(p6552, ng) + p6551, 0.0, 1.0);
    precise float3 p6585 = p6578 * (((float3)(asfloat(0x3e3851ecu))) - p6573) + p6573;
    precise float3 p6591 = (p6585 + ((float3)(p6504))) * p6585;
    precise float p6597 = clamp(dot(n, ng) * 0.5 + 0.5, 0.0, 1.0);
    precise float p6601 = clamp(dot(reflection, ng) * 0.5 + 0.5, 0.0, 1.0);
    precise float p6603 = dot(p6552, ng) * asfloat(0x3e371555u) + p6556;
    precise float p6605 = dot(p6552, ng) * asfloat(0x3d838000u) + p6556;
    precise float3 p6609 = p6605 * ng + p6564;
    precise float p6612 = dot(p6609, n);
    precise float p6615 = clamp((p6597 - p6603) - p6612, 0.0, 1.0);
    precise float3 p6616 = p6591 * p6615;
    precise float p6619 = dot(p6609, reflection);
    precise float p6622 = clamp((p6601 - p6603) - p6619, 0.0, 1.0);
    precise float p6624 = clamp(1.0 - p6597, 0.0, 1.0);
    precise float3 p6628 = p6624 * p6573 + p6616;
    precise float p6632 = clamp(1.0 - p6601, 0.0, 1.0);
    precise float3 p6634 = (p6632 + p6622) * p6573;
    precise float p6637 = dot(ng, inputs.highlight_p99);
    precise float p6638 = clamp(p6637, 0.0, 1.0);
    precise float3 p6643 = (p6638 - p6637) * ng + inputs.highlight_p99;
    if (!qcm_eyelash_c1_positive_length(p6643)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p6646 = 1.0 - p6638;
    precise float p6648 = max(dot(n, p6643), 0.0);
    precise float p6650 = clamp(p6612 + p6603, 0.0, 1.0);
    precise float p6651 = p6650 * p6646;
    precise float p6659 = clamp(dot(p6552, qcm_eyelash_c1_source_normalize(p6643)) + p6551, 0.0, 1.0);
    precise float p6662 = p6646 * (1.0 - p6504) + p6504;
    precise float p6663 = min(p6659, p6662);
    precise float p6665 = p6663 * p6648 + p6651;
    precise float p6667 = max(dot(reflection, p6643), 0.0);
    precise float p6669 = clamp(p6619 + p6603, 0.0, 1.0);
    precise float p6672 = p6669 * p6646 + p6667 * p6663;
    precise float3 p6674 = p6628 + ((float3)(p6665));
    precise float3 p6677 = ((float3)(p6672)) + p6634;
    precise float p6684 = asfloat((inputs.cb3_30_w << 23u) + 1065353216u);
    precise float p6687 = p6684 * inputs.cb3_30_x;
    precise float3 p6688 = p6687 * inputs.irradz_p262;
    precise float3 p6713 = p6688 * p6674;
    precise float3 p6694 = p6688 * p6677;
    if ((inputs.p6412 != 1.0) && (inputs.cb3_724_x != 0u)) {
        precise float p6708 = inputs.cb3_724_w * (inputs.p6412 + (-1.0)) + 1.0;
        p6713 = p6708 * p6713;
    }
    result.diffuse_p6717 = p6713;
    result.fallback_reflection_p6731 = p6694;
    if (global_branch) {
        result.diffuse_p6717 = float3(0.0, dot(p6713, qcm_eyelash_luma709()), 0.0);
        result.fallback_reflection_p6731 = float3(0.0, dot(p6694, qcm_eyelash_luma709()), 0.0);
    }
    result.status.supported = qcm_eyelash_finite3(result.diffuse_p6717) &&
        qcm_eyelash_finite3(result.fallback_reflection_p6731);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

// c1 %14858..14869/%14907..14911 AFTER original light loops. Light-loop order,
// sampling, visibility, optional post-ray/scene contribution must be completed
// by caller. Native B multiplication order differs from R/G and is preserved.
qcm_EyelashPostLightTint qcm_eyelash_c1_post_light_tint(bool resolved, float3 specular_p14858, float3 diffuse_p14861, float3 completed_color_p5718, float instance_scale_p14865) {
    qcm_EyelashPostLightTint result = (qcm_EyelashPostLightTint)0;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches;
    if (!resolved) { result.status.issues |= qcm_eyelash_issue_unresolved; }
    if (!qcm_eyelash_finite3(specular_p14858) || !qcm_eyelash_finite3(diffuse_p14861) ||
        !qcm_eyelash_finite3(completed_color_p5718) || !qcm_eyelash_finite(instance_scale_p14865)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    result.specular_p14867 = instance_scale_p14865 * specular_p14858;
    result.diffuse_p14908 = float3((diffuse_p14861.x * completed_color_p5718.x) * instance_scale_p14865, (diffuse_p14861.y * completed_color_p5718.y) * instance_scale_p14865, (instance_scale_p14865 * diffuse_p14861.z) * completed_color_p5718.z);
    result.status.supported = qcm_eyelash_finite3(result.specular_p14867) &&
        qcm_eyelash_finite3(result.diffuse_p14908);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashFinalFrame {
    qcm_EyelashStatus status;
    bool discard_requested;
    float3 rgb_p17295;
    float alpha_p17298;
    float global_contribution_p17285;
};

// Main %17254..17298. Caller supplies COMPLETED p17255..17257 through the
// unresolved scene/fog/frame path %149xx..172xx, never a neutral replacement.
// global_branch is exact %3978 bit0. global_p17271 is its prior completed
// frame value, p3890 is the original mode switch fallback, cb3[25].y the actual
// threshold. The real GPU c8.x (not file proof) selects bits7..9 mode1/2/other.
qcm_EyelashFinalFrame qcm_eyelash_c1_final_frame_branch(bool resolved, float3 scene_rgb_p17255, float ordinary_alpha_p14880, bool global_branch, bool global_values_resolved, uint actual_gpu_c8_x, float global_p17271, float native_p3890, float cb3_25_y_p17280) {
    qcm_EyelashFinalFrame result = (qcm_EyelashFinalFrame)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches;
    if (!resolved || (global_branch && !global_values_resolved)) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(scene_rgb_p17255) || !qcm_eyelash_finite(ordinary_alpha_p14880) ||
        (global_branch && (!qcm_eyelash_finite(global_p17271) || !qcm_eyelash_finite(native_p3890) ||
        !qcm_eyelash_finite(cb3_25_y_p17280)))) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    result.rgb_p17295 = scene_rgb_p17255;
    result.alpha_p17298 = ordinary_alpha_p14880;
    if (global_branch) {
        uint mode = (actual_gpu_c8_x >> 7u) & 7u;
        precise float p17279 = native_p3890;
        if (mode == 1u) { p17279 = 1.0; }
        if (mode == 2u) { p17279 = 0.0; }
        precise float p17283 = clamp((global_p17271 - cb3_25_y_p17280) * 10.0, 0.0, 1.0);
        result.global_contribution_p17285 = p17283 * (p17279 - ordinary_alpha_p14880);
        result.alpha_p17298 = result.global_contribution_p17285 + ordinary_alpha_p14880;
        result.rgb_p17295 = float3(scene_rgb_p17255.y + scene_rgb_p17255.x, result.alpha_p17298 * global_p17271, 0.0);
    } else {
        precise float p17290 = max(scene_rgb_p17255.x, max(scene_rgb_p17255.y, scene_rgb_p17255.z));
        precise float p17291 = max(p17290, ordinary_alpha_p14880);
        result.discard_requested = !(p17291 > asfloat(0x38800000u));
    }
    result.status.supported = qcm_eyelash_finite3(result.rgb_p17295) &&
        qcm_eyelash_finite(result.alpha_p17298) && qcm_eyelash_finite(result.global_contribution_p17285);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}

struct qcm_EyelashNativeMrt {
    qcm_EyelashStatus status;
    bool discard_requested;
    float4 target0;
    float3 target1_rgb;
};

// Main %17369..17401 only. Attenuation is completed original p17370/75/76,
// from actual scene samples/flags; not ordinary RGB background interpolation.
// Final prefix c8.z bit13 erases RGB AFTER material lighting and output cap;
// alpha and Target1 still remain. Target1 is native RGB, no invented A channel.
qcm_EyelashNativeMrt qcm_eyelash_c1_native_mrt_tail(qcm_EyelashFinalFrame frame_output, bool tail_inputs_resolved, float3 completed_attenuation_p17370, uint actual_gpu_c8_z) {
    qcm_EyelashNativeMrt result = (qcm_EyelashNativeMrt)0;
    result.status = frame_output.status;
    result.status.external_requirements |= qcm_eyelash_external_accumulation_resolve |
        qcm_eyelash_external_sampling;
    result.status.supported = false;
    result.discard_requested = frame_output.discard_requested;
    if (!frame_output.status.supported || !tail_inputs_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(completed_attenuation_p17370)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) { return result; }
    // A discarded lane does not evaluate this log/MRT path as a contribution.
    if (result.discard_requested) {
        result.status.supported = true;
        return result;
    }
    precise float3 rgb = completed_attenuation_p17370 * frame_output.rgb_p17295;
    precise float alpha = frame_output.alpha_p17298;
    precise float log_argument = 1.0 - alpha * asfloat(0x3f7ffc00u);
    if (!qcm_eyelash_finite(log_argument) || !(log_argument > 0.0)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float p17384 = 0.0; // Explicit original alpha>2^-14 phi else for Target1.B.
    if (!(alpha > asfloat(0x38800000u))) {
        p17384 = dot(rgb, float3(asfloat(0x3e991687u), asfloat(0x3f1645a2u), asfloat(0x3de978d5u)));
    }
    precise float p17388 = log2(log_argument) * asfloat(0xbf317218u);
    precise float p17390 = dot(completed_attenuation_p17370, qcm_eyelash_luma709()) * alpha;
    precise float3 target0_rgb = min(rgb, ((float3)(32255.0)));
    if ((actual_gpu_c8_z & 0x00002000u) != 0u) { target0_rgb = ((float3)(0.0)); }
    result.target0 = float4(target0_rgb, min(alpha, 32255.0));
    result.target1_rgb = float3(p17390, p17388, p17384);
    result.status.supported = qcm_eyelash_finite3(rgb) && qcm_eyelash_finite3(result.target1_rgb);
    if (!result.status.supported) { result.status.issues |= qcm_eyelash_issue_domain; }
    return result;
}