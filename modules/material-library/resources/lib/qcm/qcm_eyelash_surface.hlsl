// Pure material reference for the two evidenced Valeria LOD0 c1 records.
// Main PS c1aac95173c9514a3faaff6afcbb7acd417c7a83402ad551c634375cf364d158;
// preparation PS 2f8bddf22f415739916c2379143c18578502b6cd7ec14609d041cd59d37e34a7.
// Provider owns full GameIdentity, shader/techset/material identity, raw layout
// and texture views. This file declares no resources, entry points or lighting.
// requires:
// Self-contained; neither PS7af nor f586 lighting is assumed.
//
// Status.supported means only the particular pure operation's declared domain.
// A false status requires the caller to stop that operation; zero-initialized
// fields are not fallback material values. external_requirements describe work
// outside that operation, not an instruction to default its inputs to neutral.
// All arithmetic must remain finite; rsqrt/log domains are checked explicitly.
// WGSL arithmetic/intrinsics preserve the recovered expression grouping but
// have not been proved bit-identical to original fast DXIL/native execution.

static const uint qcm_eyelash_issue_layout = 1u;
static const uint qcm_eyelash_issue_words = 2u;
static const uint qcm_eyelash_issue_samples = 4u;
static const uint qcm_eyelash_issue_domain = 8u;
static const uint qcm_eyelash_issue_frame = 16u;
static const uint qcm_eyelash_issue_unresolved = 32u;
static const uint qcm_eyelash_issue_remap = 64u;
static const uint qcm_eyelash_issue_optical = 128u;

static const uint qcm_eyelash_external_sampling = 1u;
static const uint qcm_eyelash_external_instance_uv = 2u;
static const uint qcm_eyelash_external_instance_rgb_normal = 4u;
static const uint qcm_eyelash_external_aux_decal_wetness = 8u;
static const uint qcm_eyelash_external_c1_lighting = 16u;
static const uint qcm_eyelash_external_frame_branches = 32u;
static const uint qcm_eyelash_external_preparation_depth_bins = 64u;
static const uint qcm_eyelash_external_accumulation_resolve = 128u;

struct qcm_EyelashStatus {
    bool supported;
    uint issues;
    uint external_requirements;
};

// These are native provider bytes. The shader and pass contract is checked
// independently; coefficients and UV inputs remain material instance data.
// File lane3 overrides do not prove the original draw's instance flags clear.
struct qcm_EyelashC1Record {
    uint layer_count;
    bool validated;
    uint4 c8;
    uint4 r85;
    uint4 r86;
    uint4 r87;
    uint4 r88;
    uint4 r89;
    uint4 r90;
    uint4 r91;
    uint4 r92;
    uint4 r93;
};
qcm_EyelashC1Record qcm_EyelashC1Record_make(uint layer_count, bool validated, uint4 c8, uint4 r85, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r92, uint4 r93) { qcm_EyelashC1Record result_struct = {layer_count, validated, c8, r85, r86, r87, r88, r89, r90, r91, r92, r93}; return result_struct; }

// Caller has sampled native views at the specified UV, retaining original
// channel order. color71.rgb is already sRGB-decoded linear RGB; its alpha is
// unchanged. normal72 is linear UNORM RGBA; coverage74 is linear BC4.R.
// C71@300/N72@304 use native dynamic s9; 74@312/78@328 use s11 and layer UV.
// gate81@332 uses s11 and PRIMARY UV. The real filter/LOD/bias is caller-owned.
// Actual 78/81 share native resident DXGI29 sRGB: alpha remains unchanged and
// gate R is after that view's sRGB transfer. The library invents no white sample.
// present bit0=C71, bit1=N72, bit2=74.R, bit3=81.R, bit4=78.alpha.
// Bit24 supplies side R/B=1 in this branch; it does not remove side alpha.
struct qcm_EyelashFileSamples {
    uint present;
    float4 color71;
    float4 normal72;
    float coverage74_r;
    float gate81_r;
    float side78_alpha;
};
qcm_EyelashFileSamples qcm_EyelashFileSamples_make(uint present, float4 color71, float4 normal72, float coverage74_r, float gate81_r, float side78_alpha) { qcm_EyelashFileSamples result_struct = {present, color71, normal72, coverage74_r, gate81_r, side78_alpha}; return result_struct; }

struct qcm_EyelashUv {
    qcm_EyelashStatus status;
    float2 layer_uv;
};

struct qcm_EyelashNormalFrame {
    qcm_EyelashStatus status;
    float3 signed_raw_geometric_normal;
    float3 signed_raw_tangent;
    float3 signed_raw_bitangent;
    float3 local_normal;
    float3 world_normal;
};

struct qcm_EyelashFileLayer {
    qcm_EyelashStatus status;
    // Pre-instance/aux/decal values, NOT finished material/light inputs.
    float3 color_p2141_rgb;
    float encoded_s_p2144;
    float g_source_p2231;
    float2 normal_xy_p2232;
    float micro_shadow_p2234;
    float gate_color_weight_p977;
    float raw_tw_p2758;
    float color_luma_p2145;
    float scalar_p2149;
    // Preserve source roles without inventing physical units/lobe names.
    float2 side_selected_rb_p2241;
    float side_alpha_product_p2245;
    float side_p2288;
    float3 side_p2291_rgb;
    float side_p2289;
    float side_p2290;
    float side_p2294;
    float side_p2295;
};

struct qcm_EyelashDiffuseF0 {
    qcm_EyelashStatus status;
    float3 diffuse_p3901;
    float3 f0_p3910;
    float smoothness_p3913;
};

// Resolved ORIGINAL instance opacity/flags and auxiliary path. These must be
// supplied independently for main/preparation; file metadata is insufficient.
// instance_opacity_word contains %219 (main) / %145 (prep) bitcast word; its
// high f16 is %2966/%1998. flags_word is %204 (main) / %137 (prep).
// aux_value is exact %3850 (main) / %2582 (prep), not an invented texture value.
struct qcm_EyelashCoverageInputs {
    bool instance_resolved;
    uint instance_opacity_word;
    uint flags_word;
    bool auxiliary_resolved;
    bool auxiliary_enabled;
    float auxiliary_value;
};

struct qcm_EyelashCoverage {
    qcm_EyelashStatus status;
    float instance_opacity;
    float instance_coverage_p3006;
    float completed_coverage;
};

// Main needs actual finished Q=%9591..9593 and A=%9555 from THIS c1 shader.
// Prefix bit22 clear does not license suppressing Q/A arithmetic or assuming
// scene/decal/angular replacement or finite specular energy from another PS.
struct qcm_EyelashMainAlphaInputs {
    bool ordinary_branch_selected_and_resolved;
    bool q_a_resolved;
    float3 q_p9591;
    float a_p9555;
    bool global_branch_resolved;
    bool global_contribution_enabled;
    float global_contribution_p17285;
};

struct qcm_EyelashMainAlpha {
    qcm_EyelashStatus status;
    float3 first_coverage_p9640;
    float3 second_coverage_p14876;
    float ordinary_alpha_p14880;
    float final_alpha_p17298;
};

// Prep uses its OWN completed %4156..4158, never main Q*A. The enabled global
// contribution is %5498; its final operation is addition, not replacement.
struct qcm_EyelashPrepAlphaInputs {
    bool ordinary_branch_selected_and_resolved;
    bool transmission_resolved;
    float3 transmission_p4156;
    bool global_branch_resolved;
    bool global_contribution_enabled;
    float global_contribution_p5498;
};
qcm_EyelashPrepAlphaInputs qcm_EyelashPrepAlphaInputs_make(bool ordinary_branch_selected_and_resolved, bool transmission_resolved, float3 transmission_p4156, bool global_branch_resolved, bool global_contribution_enabled, float global_contribution_p5498) { qcm_EyelashPrepAlphaInputs result_struct = {ordinary_branch_selected_and_resolved, transmission_resolved, transmission_p4156, global_branch_resolved, global_contribution_enabled, global_contribution_p5498}; return result_struct; }

struct qcm_EyelashPrepAlpha {
    qcm_EyelashStatus status;
    float3 first_coverage_p4165;
    float3 second_coverage_p4179;
    float ordinary_alpha_p4183;
    float final_alpha_p5501;
    // Original %5506 branch: false means it enters optical/bin writing.
    bool contributes_before_depth_bins;
};

struct qcm_EyelashPrepOptical {
    qcm_EyelashStatus status;
    bool contributes_before_depth_bins;
    bool optical_evaluated;
    float luma_p5517;
    float log_argument_p5519;
    float optical_before_quantization_p5522;
};

bool qcm_eyelash_finite(float value) {
    return (asuint(value) & 0x7f800000u) != 0x7f800000u;
}

bool qcm_eyelash_finite2(float2 value) {
    return all((asuint(value) & ((uint2)(0x7f800000u))) != ((uint2)(0x7f800000u)));
}

bool qcm_eyelash_finite3(float3 value) {
    return all((asuint(value) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}

bool qcm_eyelash_unit(float value) {
    return qcm_eyelash_finite(value) && value >= 0.0 && value <= 1.0;
}

bool qcm_eyelash_unit4(float4 value) {
    uint4 bits = asuint(value);
    return all((bits & ((uint4)(0x7f800000u))) != ((uint4)(0x7f800000u))) &&
        all(value >= ((float4)(0.0))) && all(value <= ((float4)(1.0)));
}

float qcm_eyelash_half(uint code) {
    return float2(f16tof32((code & 65535u) & 65535u), f16tof32((code & 65535u) >> 16u)).x;
}

float3 qcm_eyelash_packed3(uint word) {
    return float3(qcm_eyelash_half((word << 4u) & 32752u), qcm_eyelash_half((word >> 7u) & 32752u), qcm_eyelash_half((word >> 22u) << 5u));
}

float3 qcm_eyelash_rgb_bytes(uint word) {
    return float3(float(word & 255u), float((word >> 8u) & 255u), float((word >> 16u) & 255u));
}

float3 qcm_eyelash_luma709() {
    return float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u));
}

// Supported c1 branches of the file preview, with separate runtime inputs.
// first140/stride204 means r85 starts @140, NOT PS7af first204 or resource364.
qcm_EyelashStatus qcm_eyelash_c1_file_support(qcm_EyelashC1Record record) {
    qcm_EyelashStatus result = (qcm_EyelashStatus)0;
    result.external_requirements = qcm_eyelash_external_sampling |
        qcm_eyelash_external_instance_uv | qcm_eyelash_external_instance_rgb_normal |
        qcm_eyelash_external_aux_decal_wetness | qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches | qcm_eyelash_external_accumulation_resolve;
    if (record.layer_count != 1u || !record.validated) {
        result.issues |= qcm_eyelash_issue_layout;
    }
    // The current provider contract validates consumed shader operations:
    // local C/N, continuous mask, diffusion, side alpha and affine scrolling.
    // Unsupported atlas/Ready/tint/remap/side/instance producers are declared
    // capabilities, not a captured flags/execution/atlas qualification tuple.
    result.supported = result.issues == 0u;
    return result;
}

// Main %1430..1605. This is FILE/PRE-INSTANCE UV, not proof of a live draw.
// Keep centered subtraction/addition, rotations and explicit FMad grouping.
// Zero animation coefficients make finite scene_time irrelevant algebraically;
// do not replace this by primary_uv to claim identical native rounding.
qcm_EyelashUv qcm_eyelash_c1_file_layer_uv_without_instance_override(qcm_EyelashC1Record record, float2 primary_uv, float scene_time) {
    qcm_EyelashUv result = (qcm_EyelashUv)0;
    result.status = qcm_eyelash_c1_file_support(record);
    if (!result.status.supported) {
        return result;
    }
    if (!qcm_eyelash_finite2(primary_uv) || !qcm_eyelash_finite(scene_time)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        result.status.supported = false;
        return result;
    }
    precise float3 tile_angle = qcm_eyelash_packed3(record.r85.z);
    precise float2 centered_scale = float2(f16tof32((record.r89.w) & 65535u), f16tof32((record.r89.w) >> 16u));
    precise float2 file_offset = float2(f16tof32((record.r85.w) & 65535u), f16tof32((record.r85.w) >> 16u));
    precise float2 scroll = float2(f16tof32((record.r89.z) & 65535u), f16tof32((record.r89.z) >> 16u));
    precise float spin = qcm_eyelash_half(record.r89.y >> 16u);
    precise float2 scroll_time = scene_time * scroll;
    precise float2 animated_offset = frac(scroll_time) + file_offset;
    precise float spin_time = scene_time * spin;
    precise float spin_fraction = frac(spin_time);
    precise float spin_angle = spin_fraction * asfloat(0x40c90fdbu);
    precise float angle = spin_angle + tile_angle.z;
    precise float sin_angle = sin(angle);
    precise float cos_angle = cos(angle);
    precise float negative_sin = asfloat(0x80000000u) - sin_angle;
    precise float2 centered = primary_uv - ((float2)(0.5));
    precise float2 center_scaled = centered * centered_scale;
    precise float2 shifted = center_scaled + ((float2)(0.5));
    precise float2 scaled = shifted * tile_angle.xy;
    precise float x_product = scaled.x * cos_angle;
    precise float y_product = scaled.x * sin_angle;
    precise float2 rotated = float2(mad(negative_sin, scaled.y, x_product), mad(cos_angle, scaled.y, y_product));
    result.layer_uv = animated_offset + rotated;
    if (!qcm_eyelash_finite2(result.layer_uv)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        result.status.supported = false;
    }
    return result;
}

// Main %977, %1734, %2141..2149, %2231..2295 -> first-layer loop phis.
// Mask74 is continuous R: bit23 clear. First layer replaces local attributes;
// raw_tw remains a distinct mask/gate/COLOR product, not color71 alpha.
qcm_EyelashFileLayer qcm_eyelash_c1_file_layer(qcm_EyelashC1Record record, qcm_EyelashFileSamples samples, float raw_color_x) {
    qcm_EyelashFileLayer result = (qcm_EyelashFileLayer)0;
    result.status = qcm_eyelash_c1_file_support(record);
    if (!result.status.supported) {
        return result;
    }
    if ((samples.present & 31u) != 31u) {
        result.status.issues |= qcm_eyelash_issue_samples;
    }
    if (!qcm_eyelash_unit4(samples.color71) || !qcm_eyelash_unit4(samples.normal72) ||
        !qcm_eyelash_unit(samples.coverage74_r) || !qcm_eyelash_unit(samples.gate81_r) ||
        !qcm_eyelash_unit(samples.side78_alpha) || !qcm_eyelash_finite(raw_color_x)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) {
        result.status.supported = false;
        return result;
    }
    result.gate_color_weight_p977 = samples.gate81_r * raw_color_x;
    result.raw_tw_p2758 = samples.coverage74_r * result.gate_color_weight_p977;

    precise float3 tint = qcm_eyelash_rgb_bytes(record.r88.x) * asfloat(0x3b808081u);
    precise float3 tint_squared = tint * tint;
    precise float3 tint_delta = tint_squared - ((float3)(1.0));
    precise float3 tint_mask_product = 1.0 * tint_delta;
    precise float3 tint_gain = tint_mask_product + ((float3)(1.0));
    result.color_p2141_rgb = tint_gain * samples.color71.rgb;
    precise float s_gain = float(record.r86.x & 255u);
    precise float s_bias = float((record.r86.x >> 8u) & 255u);
    precise float s_product = samples.color71.a * s_gain;
    precise float s_shifted = s_product + s_bias;
    result.encoded_s_p2144 = s_shifted * asfloat(0x3b808080u);
    result.color_luma_p2145 = dot(result.color_p2141_rgb, qcm_eyelash_luma709());
    precise float scalar_product = result.color_luma_p2145 * float((record.r86.z >> 8u) & 255u);
    precise float scalar_shifted = scalar_product + float(record.r86.z & 255u);
    precise float scalar_scaled = scalar_shifted * asfloat(0x3b808081u);
    result.scalar_p2149 = clamp(scalar_scaled, 0.0, 1.0);

    precise float g_product = samples.normal72.r * float(record.r86.y & 255u);
    precise float g_shifted = g_product + float((record.r86.y >> 8u) & 255u);
    result.g_source_p2231 = g_shifted * asfloat(0x3b808080u);
    precise float normal_strength = float((record.r86.y >> 16u) & 255u) * asfloat(0x3b808080u);
    precise float2 ga_centered = samples.normal72.ga - ((float2)(0.5));
    precise float2 ga_scaled = ga_centered * normal_strength;
    precise float2 ga_shifted = ga_scaled + ((float2)(0.5));
    precise float2 ga_doubled = ga_shifted * 2.0;
    precise float2 ga_decoded = ga_doubled - ((float2)(1.0));
    precise float oct_x = (ga_decoded.x + ga_decoded.y) * 0.5;
    precise float oct_y = (ga_decoded.x - ga_decoded.y) * 0.5;
    precise float first_z = 1.0 - abs(oct_x);
    precise float oct_z = first_z - abs(oct_y);
    precise float3 oct_source = float3(oct_x, oct_y, oct_z);
    precise float oct_squared = dot(oct_source, oct_source);
    if (!qcm_eyelash_finite(oct_squared) || oct_squared <= 0.0) {
        result.status.issues |= qcm_eyelash_issue_domain;
        result.status.supported = false;
        return result;
    }
    precise float oct_inverse_length = rsqrt(oct_squared);
    precise float2 decoded_xy = oct_source.xy * oct_inverse_length;
    // Actual secondary-basis bit21 clear: keep native dot grouping with rows.
    result.normal_xy_p2232 = float2(dot(decoded_xy, float2(1.0, 0.0)), dot(decoded_xy, float2(0.0, 1.0)));
    result.micro_shadow_p2234 = samples.normal72.b;

    // Bit24 makes selected side R/B unity; bit14 STILL reads side alpha.
    result.side_selected_rb_p2241 = ((float2)(1.0));
    precise float3 packed_r87z = qcm_eyelash_packed3(record.r87.z);
    result.side_alpha_product_p2245 = samples.side78_alpha * packed_r87z.x;
    result.side_p2288 = max(result.side_alpha_product_p2245, asfloat(0x3b808081u));
    precise float3 color_ratio = ((float3)(1.0));
    if (result.color_luma_p2145 > asfloat(0x33ff8cf1u)) {
        precise float inverse_luma = 1.0 / result.color_luma_p2145;
        precise float3 ratio_source = inverse_luma * result.color_p2141_rgb;
        color_ratio = clamp(ratio_source, ((float3)(0.0)), ((float3)(1.0)));
    }
    // %1875 is r93.y (@272), not r93.x (@268).
    precise float3 side_packed_p1878 = qcm_eyelash_packed3(record.r93.y);
    precise float3 side_ratio_delta = color_ratio - side_packed_p1878;
    precise float side_weight = float(record.r87.x >> 24u) * asfloat(0x3b808081u);
    precise float3 side_ratio_product = side_ratio_delta * side_weight;
    result.side_p2291_rgb = side_ratio_product + side_packed_p1878;
    // These zeroes are exact disabled file selectors, NOT missing-input defaults.
    result.side_p2289 = 0.0; // bit15 clear -> %2264
    result.side_p2290 = 0.0; // bit17 clear -> %2255
    result.side_p2294 = 0.0; // bit17 clear -> %2254
    result.side_p2295 = 0.0; // bit18 clear -> %2257
    if (!qcm_eyelash_finite(result.raw_tw_p2758) || !qcm_eyelash_finite3(result.color_p2141_rgb) ||
        !qcm_eyelash_finite2(result.normal_xy_p2232) || !qcm_eyelash_finite3(result.side_p2291_rgb) ||
        !qcm_eyelash_finite(result.side_p2288)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        result.status.supported = false;
    }
    return result;
}

// Main %245..260 and %3024..3062: raw interpolants, no normalization/repair
// before cross. raw_tangent_w is its full value, not sign(w). Front sign always
// affects N; prefix c8.y bit12 flips T/B only on backfaces (actual bit12 clear).
// normal_xy must be caller-COMPLETED layer/overlay XY; a file result alone does
// not establish native instance/scene normal completion.
qcm_EyelashNormalFrame qcm_eyelash_c1_normal_frame(float3 raw_n, float3 raw_t, float raw_tangent_w, bool front_facing, uint c8_y, float2 completed_normal_xy, bool normal_overlays_resolved) {
    qcm_EyelashNormalFrame result = (qcm_EyelashNormalFrame)0;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting;
    if (!normal_overlays_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(raw_n) || !qcm_eyelash_finite3(raw_t) ||
        !qcm_eyelash_finite(raw_tangent_w) || !qcm_eyelash_finite2(completed_normal_xy)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    precise float front_sign = select(front_facing, 1.0, -1.0);
    result.signed_raw_geometric_normal = raw_n * front_sign;
    precise float cross_x = raw_n.y * raw_t.z - raw_n.z * raw_t.y;
    precise float cross_y = raw_n.z * raw_t.x - raw_n.x * raw_t.z;
    precise float cross_z = raw_n.x * raw_t.y - raw_n.y * raw_t.x;
    precise float3 raw_b = float3(cross_x, cross_y, cross_z) * raw_tangent_w;
    precise float xy_squared = dot(completed_normal_xy, completed_normal_xy);
    precise float z_correction = xy_squared * asfloat(0x3f19999au);
    precise float local_z = 1.0 - z_correction;
    precise float3 local_source = float3(completed_normal_xy, local_z);
    precise float local_squared = dot(local_source, local_source);
    if (!qcm_eyelash_finite(local_squared) || local_squared <= 0.0) {
        result.status.issues |= qcm_eyelash_issue_frame;
        return result;
    }
    precise float local_inverse_length = rsqrt(local_squared);
    result.local_normal = float3(local_inverse_length * completed_normal_xy, local_z * local_inverse_length);
    bool flip_back_tangent = !front_facing && (c8_y & 4096u) != 0u;
    precise float tangent_sign = select(flip_back_tangent, -1.0, 1.0);
    result.signed_raw_tangent = tangent_sign * raw_t;
    result.signed_raw_bitangent = tangent_sign * raw_b;
    precise float3 geometric_term = result.local_normal.z * result.signed_raw_geometric_normal;
    precise float3 tangent_term = result.local_normal.x * result.signed_raw_tangent;
    precise float3 first = tangent_term + geometric_term;
    precise float3 bitangent_term = result.local_normal.y * result.signed_raw_bitangent;
    precise float3 world_source = first + bitangent_term;
    precise float world_squared = dot(world_source, world_source);
    if (!qcm_eyelash_finite(world_squared) || world_squared <= 0.0) {
        result.status.issues |= qcm_eyelash_issue_frame;
        return result;
    }
    result.world_normal = world_source * rsqrt(world_squared);
    if (!qcm_eyelash_finite3(result.local_normal) || !qcm_eyelash_finite3(result.world_normal)) {
        result.status.issues |= qcm_eyelash_issue_frame;
        return result;
    }
    result.status.supported = true;
    return result;
}

// Main %3892..3913: completed %3872..3874/%3881/%3883 are caller inputs.
// No S<=.1 restriction is borrowed from another shader. Native SAT operations
// below are part of c1's formula; they are not exceptional-value extensions.
qcm_EyelashDiffuseF0 qcm_eyelash_c1_diffuse_f0(float3 completed_color, float completed_s, float completed_g, bool material_overlays_resolved) {
    qcm_EyelashDiffuseF0 result = (qcm_EyelashDiffuseF0)0;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting;
    if (!material_overlays_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite3(completed_color) || !qcm_eyelash_finite(completed_s) ||
        !qcm_eyelash_finite(completed_g)) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    precise float shifted_s = completed_s + asfloat(0xbdcccccdu);
    precise float saturated_shift = clamp(shifted_s, 0.0, 1.0);
    precise float rgb_weight = saturated_shift * asfloat(0x3f8e38e4u);
    precise float scalar_f0 = min(completed_s, asfloat(0x3dcccccdu));
    precise float remaining_weight = 1.0 - rgb_weight;
    precise float diffuse_weight = clamp(remaining_weight, 0.0, 1.0);
    precise float3 diffuse_source = diffuse_weight * completed_color;
    precise float3 rgb_f0_source = rgb_weight * completed_color;
    precise float3 f0_source = rgb_f0_source + ((float3)(scalar_f0));
    if (!qcm_eyelash_finite3(diffuse_source) || !qcm_eyelash_finite3(f0_source)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.diffuse_p3901 = clamp(diffuse_source, ((float3)(0.0)), ((float3)(1.0)));
    result.f0_p3910 = clamp(f0_source, ((float3)(0.0)), ((float3)(1.0)));
    result.smoothness_p3913 = clamp(completed_g, 0.0, 1.0);
    result.status.supported = true;
    return result;
}

// Main %2983..3006 / prep corresponding instance remap and auxiliary addition.
// The ordinary instance lane has NO saturation. Remapped lane SATs are native.
// Reject byte2=0/zero denominator; no epsilon or arbitrary clamp extension.
qcm_EyelashCoverage qcm_eyelash_c1_continuous_coverage(float raw_tw, qcm_EyelashCoverageInputs inputs) {
    qcm_EyelashCoverage result = (qcm_EyelashCoverage)0;
    result.status.external_requirements = qcm_eyelash_external_c1_lighting |
        qcm_eyelash_external_frame_branches | qcm_eyelash_external_accumulation_resolve;
    if (!inputs.instance_resolved || !inputs.auxiliary_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    result.instance_opacity = qcm_eyelash_half(inputs.instance_opacity_word >> 16u);
    if (!qcm_eyelash_finite(raw_tw) || !qcm_eyelash_finite(result.instance_opacity) ||
        (inputs.auxiliary_enabled && !qcm_eyelash_finite(inputs.auxiliary_value))) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    if ((inputs.flags_word & 1u) == 0u) {
        result.instance_coverage_p3006 = result.instance_opacity * raw_tw;
    } else {
        uint denominator_byte = (inputs.flags_word >> 16u) & 255u;
        if (denominator_byte == 0u) {
            result.status.issues |= qcm_eyelash_issue_remap;
            return result;
        }
        precise float t = float((inputs.flags_word >> 8u) & 255u) * asfloat(0x3b808081u);
        precise float scale = asfloat(0x437effffu) / float(denominator_byte);
        precise float one_plus_t = t + 1.0;
        precise float opacity_scaled = result.instance_opacity * one_plus_t;
        precise float opacity_shifted = opacity_scaled - t;
        precise float a0 = clamp(opacity_shifted, 0.0, 1.0);
        precise float weight_scaled = raw_tw * scale;
        precise float u = clamp(weight_scaled, 0.0, 1.0);
        precise float hi_source = one_plus_t - a0;
        precise float hi = clamp(hi_source, 0.0, 1.0);
        precise float one_minus_t = 1.0 - t;
        precise float lo_source = one_minus_t - a0;
        precise float lo = clamp(lo_source, 0.0, 1.0);
        precise float remap_denominator = hi - lo;
        precise float remap_numerator = u - lo;
        if (!qcm_eyelash_finite(opacity_scaled) || !qcm_eyelash_finite(weight_scaled) ||
            !qcm_eyelash_finite(remap_denominator) || remap_denominator == 0.0) {
            result.status.issues |= qcm_eyelash_issue_remap;
            return result;
        }
        precise float remap_source = remap_numerator / remap_denominator;
        if (!qcm_eyelash_finite(remap_source)) {
            result.status.issues |= qcm_eyelash_issue_remap;
            return result;
        }
        precise float x = clamp(remap_source, 0.0, 1.0);
        precise float twice_x = x * 2.0;
        precise float cubic_gain = 3.0 - twice_x;
        precise float squared_x = x * x;
        result.instance_coverage_p3006 = squared_x * cubic_gain;
    }
    if (!qcm_eyelash_finite(result.instance_coverage_p3006)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.completed_coverage = result.instance_coverage_p3006;
    if (inputs.auxiliary_enabled) {
        precise float auxiliary_sum = inputs.auxiliary_value + result.instance_coverage_p3006;
        if (!qcm_eyelash_finite(auxiliary_sum)) {
            result.status.issues |= qcm_eyelash_issue_domain;
            return result;
        }
        result.completed_coverage = clamp(auxiliary_sum, 0.0, 1.0);
    }
    result.status.supported = true;
    return result;
}

// Main %9621..9642, %14870..14880, %17285..17298. Preserve BOTH source groups.
// No coverage-squared simplification, Q=0 shortcut, or PS7af A substitution.
// Global contribution is the native completed %17285, not a replacement alpha.
// This function does not evaluate the lighting-dependent terminal discard.
qcm_EyelashMainAlpha qcm_eyelash_c1_main_alpha(qcm_EyelashCoverage coverage, qcm_EyelashMainAlphaInputs inputs) {
    qcm_EyelashMainAlpha result = (qcm_EyelashMainAlpha)0;
    result.status.external_requirements = qcm_eyelash_external_frame_branches |
        qcm_eyelash_external_accumulation_resolve;
    result.status.issues = coverage.status.issues;
    if (!coverage.status.supported || !inputs.ordinary_branch_selected_and_resolved || !inputs.q_a_resolved ||
        !inputs.global_branch_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    precise float c = coverage.completed_coverage;
    if (!qcm_eyelash_finite(c) || !qcm_eyelash_finite3(inputs.q_p9591) || !qcm_eyelash_finite(inputs.a_p9555) ||
        (inputs.global_contribution_enabled && !qcm_eyelash_finite(inputs.global_contribution_p17285))) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    precise float3 q_a = inputs.q_p9591 * inputs.a_p9555;
    precise float3 first_delta = q_a + ((float3)(-1.0));
    precise float3 first_product = first_delta * c;
    result.first_coverage_p9640 = first_product + ((float3)(1.0));
    precise float3 second_delta = result.first_coverage_p9640 + ((float3)(-1.0));
    precise float3 second_product = second_delta * c;
    result.second_coverage_p14876 = second_product + ((float3)(1.0));
    precise float mean = dot(result.second_coverage_p14876, ((float3)(asfloat(0x3eaaaaabu))));
    result.ordinary_alpha_p14880 = 1.0 - mean;
    result.final_alpha_p17298 = result.ordinary_alpha_p14880;
    if (inputs.global_contribution_enabled) {
        result.final_alpha_p17298 = inputs.global_contribution_p17285 + result.ordinary_alpha_p14880;
    }
    if (!qcm_eyelash_finite3(q_a) || !qcm_eyelash_finite3(result.first_coverage_p9640) ||
        !qcm_eyelash_finite3(result.second_coverage_p14876) || !qcm_eyelash_finite(result.final_alpha_p17298)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    result.status.supported = true;
    return result;
}

// Prep %4159..4183 and %5498..5506: independent final T and coverage inputs.
// Contribution/skip marker is not a main lighting discard or raster decision.
qcm_EyelashPrepAlpha qcm_eyelash_c1_preparation_alpha(qcm_EyelashCoverage coverage, qcm_EyelashPrepAlphaInputs inputs) {
    qcm_EyelashPrepAlpha result = (qcm_EyelashPrepAlpha)0;
    result.status.external_requirements = qcm_eyelash_external_preparation_depth_bins |
        qcm_eyelash_external_accumulation_resolve;
    result.status.issues = coverage.status.issues;
    if (!coverage.status.supported || !inputs.ordinary_branch_selected_and_resolved || !inputs.transmission_resolved ||
        !inputs.global_branch_resolved) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
    }
    precise float c = coverage.completed_coverage;
    if (!qcm_eyelash_finite(c) || !qcm_eyelash_finite3(inputs.transmission_p4156) ||
        (inputs.global_contribution_enabled && !qcm_eyelash_finite(inputs.global_contribution_p5498))) {
        result.status.issues |= qcm_eyelash_issue_domain;
    }
    if (result.status.issues != 0u) {
        return result;
    }
    precise float3 first_delta = inputs.transmission_p4156 + ((float3)(-1.0));
    precise float3 first_product = first_delta * c;
    result.first_coverage_p4165 = first_product + ((float3)(1.0));
    precise float3 second_delta = result.first_coverage_p4165 + ((float3)(-1.0));
    precise float3 second_product = second_delta * c;
    result.second_coverage_p4179 = second_product + ((float3)(1.0));
    precise float mean = dot(result.second_coverage_p4179, ((float3)(asfloat(0x3eaaaaabu))));
    result.ordinary_alpha_p4183 = 1.0 - mean;
    result.final_alpha_p5501 = result.ordinary_alpha_p4183;
    if (inputs.global_contribution_enabled) {
        result.final_alpha_p5501 = inputs.global_contribution_p5498 + result.ordinary_alpha_p4183;
    }
    if (!qcm_eyelash_finite3(result.first_coverage_p4165) || !qcm_eyelash_finite3(result.second_coverage_p4179) ||
        !qcm_eyelash_finite(result.final_alpha_p5501)) {
        result.status.issues |= qcm_eyelash_issue_domain;
        return result;
    }
    precise float first_max = max(result.final_alpha_p5501, result.final_alpha_p5501);
    precise float final_max = max(result.final_alpha_p5501, first_max);
    result.contributes_before_depth_bins = !(final_max < asfloat(0x33d6bf95u));
    result.status.supported = true;
    return result;
}

// Prep %5517..5522 before original depth/bin/UAV quantization. Source Log is
// log2. The log domain must be positive/finite; SAT cannot repair an invalid
// log argument. No depth, bin index, byte packing or frame clear is fabricated.
qcm_EyelashPrepOptical qcm_eyelash_c1_preparation_optical(qcm_EyelashPrepAlpha alpha) {
    qcm_EyelashPrepOptical result = (qcm_EyelashPrepOptical)0;
    result.status.external_requirements = qcm_eyelash_external_preparation_depth_bins |
        qcm_eyelash_external_accumulation_resolve;
    result.status.issues = alpha.status.issues;
    if (!alpha.status.supported) {
        result.status.issues |= qcm_eyelash_issue_unresolved;
        return result;
    }
    result.contributes_before_depth_bins = alpha.contributes_before_depth_bins;
    // Native skip branch performs no optical write; do not claim computed o=0.
    if (!result.contributes_before_depth_bins) {
        result.status.supported = true;
        return result;
    }
    result.luma_p5517 = dot(((float3)(alpha.final_alpha_p5501)), qcm_eyelash_luma709());
    precise float scaled_luma = result.luma_p5517 * asfloat(0x3f7ffc00u);
    result.log_argument_p5519 = 1.0 - scaled_luma;
    if (!qcm_eyelash_finite(result.log_argument_p5519) || result.log_argument_p5519 <= 0.0) {
        result.status.issues |= qcm_eyelash_issue_optical;
        return result;
    }
    precise float optical_log = log2(result.log_argument_p5519);
    precise float optical_source = optical_log * asfloat(0xbe001725u);
    if (!qcm_eyelash_finite(optical_source)) {
        result.status.issues |= qcm_eyelash_issue_optical;
        return result;
    }
    result.optical_before_quantization_p5522 = clamp(optical_source, 0.0, 1.0);
    result.optical_evaluated = true;
    result.status.supported = true;
    return result;
}