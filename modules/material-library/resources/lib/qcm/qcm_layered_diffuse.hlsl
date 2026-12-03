// requires: qcm_skin_surface, qcm_skin_lighting, qcm_cached_numeric, qcm_skin_cached_numeric
// Bounded f323 forward diffuse core. No resource, stage, binding or frame defaults.
// Original PS f3233b084bd80a969810c1fcac1651d48a1bac4b35b1b011350e3d06d8c4b1a7;
// original text 3f672ec2e6f75cb0c8ebeda4fcd541c07aba0d963d4b0f91aa6115ba04a11676.
// F line references below refer to that complete original text, not this file.
// Caller establishes complete GameIdentity, PS, material and original sampling/view
// identity. provided means a real or explicitly authored ORIGINAL semantic input;
// it does not authorize replacing original equations with generic lighting.
// Failed payloads are uncomputed and may only be consumed when issues == 0u.
// Successful original inactive-light gates return zero contributions distinctly.
// This lib returns independent ordinary Target1 D, not original S or final RGB.
// Cached kernels retain their existing compiler-backed inference/backend boundary.
// Caller activation, actual preview execution and whole-material acceptance are separate.

static const uint qcm_layered_diffuse_issue_nonfinite = 1u;
static const uint qcm_layered_diffuse_issue_missing_input = 2u;
static const uint qcm_layered_diffuse_issue_material_branch = 4u;
static const uint qcm_layered_diffuse_issue_classification = 8u;
static const uint qcm_layered_diffuse_issue_normalization = 16u;
static const uint qcm_layered_diffuse_issue_integer_domain = 32u;
static const uint qcm_layered_diffuse_issue_numeric_domain = 64u;
static const uint qcm_layered_diffuse_issue_range = 128u;
static const uint qcm_layered_diffuse_issue_control = 256u;

// Explicit caller qualification: original runtime overlays are disabled in the
// authored preview profile. It is not a claim that uncaptured game overlays are 0.
static const uint qcm_layered_diffuse_overlay_qualified_neutral = 1u;

struct qcm_LayeredDiffuseScalarInput { bool provided; float value; };
qcm_LayeredDiffuseScalarInput qcm_LayeredDiffuseScalarInput_make(bool provided, float value) { qcm_LayeredDiffuseScalarInput result_struct = {provided, value}; return result_struct; }struct qcm_LayeredDiffuseRGBInput { bool provided; float3 value; };
qcm_LayeredDiffuseRGBInput qcm_LayeredDiffuseRGBInput_make(bool provided, float3 value) { qcm_LayeredDiffuseRGBInput result_struct = {provided, value}; return result_struct; }struct qcm_LayeredDiffuseRGBAInput { bool provided; float4 value; };
qcm_LayeredDiffuseRGBAInput qcm_LayeredDiffuseRGBAInput_make(bool provided, float4 value) { qcm_LayeredDiffuseRGBAInput result_struct = {provided, value}; return result_struct; }struct qcm_LayeredDiffuseU32Input { bool provided; uint value; };
qcm_LayeredDiffuseU32Input qcm_LayeredDiffuseU32Input_make(bool provided, uint value) { qcm_LayeredDiffuseU32Input result_struct = {provided, value}; return result_struct; }struct qcm_LayeredDiffuseI32Input { bool provided; int value; };
qcm_LayeredDiffuseI32Input qcm_LayeredDiffuseI32Input_make(bool provided, int value) { qcm_LayeredDiffuseI32Input result_struct = {provided, value}; return result_struct; }struct qcm_LayeredDiffuseWordsInput { bool provided; uint4 value; };
qcm_LayeredDiffuseWordsInput qcm_LayeredDiffuseWordsInput_make(bool provided, uint4 value) { qcm_LayeredDiffuseWordsInput result_struct = {provided, value}; return result_struct; }struct qcm_LayeredDiffuseProfileInputs {
    qcm_LayeredDiffuseU32Input original_loop_count;
    qcm_LayeredDiffuseWordsInput raw_r8;
    qcm_LayeredDiffuseU32Input runtime_flags;
    qcm_LayeredDiffuseU32Input layer_flags;
    qcm_LayeredDiffuseU32Input layer_exec;
    qcm_LayeredDiffuseU32Input r86_z;
    qcm_LayeredDiffuseU32Input r90_w;
    qcm_LayeredDiffuseU32Input overlay_qualification;
    qcm_LayeredDiffuseI32Input local_enable; // original scene71.x
};
qcm_LayeredDiffuseProfileInputs qcm_LayeredDiffuseProfileInputs_make(qcm_LayeredDiffuseU32Input original_loop_count, qcm_LayeredDiffuseWordsInput raw_r8, qcm_LayeredDiffuseU32Input runtime_flags, qcm_LayeredDiffuseU32Input layer_flags, qcm_LayeredDiffuseU32Input layer_exec, qcm_LayeredDiffuseU32Input r86_z, qcm_LayeredDiffuseU32Input r90_w, qcm_LayeredDiffuseU32Input overlay_qualification, qcm_LayeredDiffuseI32Input local_enable) { qcm_LayeredDiffuseProfileInputs result_struct = {original_loop_count, raw_r8, runtime_flags, layer_flags, layer_exec, r86_z, r90_w, overlay_qualification, local_enable}; return result_struct; }struct qcm_LayeredDiffuseMaterialInputs {
    // Final ORIGINAL prepared endpoints, after the caller's explicit overlay policy.
    qcm_LayeredDiffuseRGBInput cd; // %5414..16, never generic final RGB
    qcm_LayeredDiffuseRGBInput f0; // %5411..13, per-channel ordinary split
    qcm_LayeredDiffuseRGBInput normal; // %5417..19, retain original length
    qcm_LayeredDiffuseScalarInput occlusion; // %5421
    qcm_LayeredDiffuseScalarInput coverage; // %3545, not fragment alpha
    qcm_LayeredDiffuseScalarInput roughness_filtered; // %6152
    qcm_LayeredDiffuseScalarInput aux_diffuse; // %5424, qualified0
    qcm_LayeredDiffuseScalarInput extra_diffuse; // %4849, qualified0
    qcm_LayeredDiffuseScalarInput film_amount; // %5422, qualified0
    qcm_LayeredDiffuseRGBAInput side_rgba; // actual logical resource78 at original UV
};
qcm_LayeredDiffuseMaterialInputs qcm_LayeredDiffuseMaterialInputs_make(qcm_LayeredDiffuseRGBInput cd, qcm_LayeredDiffuseRGBInput f0, qcm_LayeredDiffuseRGBInput normal, qcm_LayeredDiffuseScalarInput occlusion, qcm_LayeredDiffuseScalarInput coverage, qcm_LayeredDiffuseScalarInput roughness_filtered, qcm_LayeredDiffuseScalarInput aux_diffuse, qcm_LayeredDiffuseScalarInput extra_diffuse, qcm_LayeredDiffuseScalarInput film_amount, qcm_LayeredDiffuseRGBAInput side_rgba) { qcm_LayeredDiffuseMaterialInputs result_struct = {cd, f0, normal, occlusion, coverage, roughness_filtered, aux_diffuse, extra_diffuse, film_amount, side_rgba}; return result_struct; }struct qcm_LayeredDiffuseMaterial {
    uint issues; uint4 raw_r8; uint runtime_flags;
    float3 cd; float3 f0; float3 normal;
    float occlusion; float coverage; float roughness_filtered;
    float h_amount; float h_material; float mark;
};
qcm_LayeredDiffuseMaterial qcm_LayeredDiffuseMaterial_make(uint issues, uint4 raw_r8, uint runtime_flags, float3 cd, float3 f0, float3 normal, float occlusion, float coverage, float roughness_filtered, float h_amount, float h_material, float mark) { qcm_LayeredDiffuseMaterial result_struct = {issues, raw_r8, runtime_flags, cd, f0, normal, occlusion, coverage, roughness_filtered, h_amount, h_material, mark}; return result_struct; }struct qcm_LayeredDiffuseSplit { uint issues; float3 cd; float3 f0; };
qcm_LayeredDiffuseSplit qcm_LayeredDiffuseSplit_make(uint issues, float3 cd, float3 f0) { qcm_LayeredDiffuseSplit result_struct = {issues, cd, f0}; return result_struct; }struct qcm_LayeredDiffuseView { uint issues; float3 away; float nv_raw; float nv; };
qcm_LayeredDiffuseView qcm_LayeredDiffuseView_make(uint issues, float3 away, float nv_raw, float nv) { qcm_LayeredDiffuseView result_struct = {issues, away, nv_raw, nv}; return result_struct; }struct qcm_LayeredDiffuseUV { uint issues; float2 value; };
qcm_LayeredDiffuseUV qcm_LayeredDiffuseUV_make(uint issues, float2 value) { qcm_LayeredDiffuseUV result_struct = {issues, value}; return result_struct; }struct qcm_LayeredDiffuseContribution { uint issues; bool enabled; float3 value; };
qcm_LayeredDiffuseContribution qcm_LayeredDiffuseContribution_make(uint issues, bool enabled, float3 value) { qcm_LayeredDiffuseContribution result_struct = {issues, enabled, value}; return result_struct; }struct qcm_LayeredDiffuseIncoming { uint issues; float3 value; };
qcm_LayeredDiffuseIncoming qcm_LayeredDiffuseIncoming_make(uint issues, float3 value) { qcm_LayeredDiffuseIncoming result_struct = {issues, value}; return result_struct; }struct qcm_LayeredDiffuseTarget1 { uint issues; float4 value; };
qcm_LayeredDiffuseTarget1 qcm_LayeredDiffuseTarget1_make(uint issues, float4 value) { qcm_LayeredDiffuseTarget1 result_struct = {issues, value}; return result_struct; }struct qcm_LayeredDiffuseAmbientInputs {
    qcm_LayeredDiffuseRGBInput front_irradiance; // %6679..81
    qcm_LayeredDiffuseRGBAInput entity48_rgba; // t11.space1 byte48
    qcm_LayeredDiffuseScalarInput effective_entity_k16; // %9230
    qcm_LayeredDiffuseScalarInput scene7_x; // %9280
    qcm_LayeredDiffuseRGBAInput t31_rgba; // native t31.space2/s3 LOD0 at ambient UV
};
qcm_LayeredDiffuseAmbientInputs qcm_LayeredDiffuseAmbientInputs_make(qcm_LayeredDiffuseRGBInput front_irradiance, qcm_LayeredDiffuseRGBAInput entity48_rgba, qcm_LayeredDiffuseScalarInput effective_entity_k16, qcm_LayeredDiffuseScalarInput scene7_x, qcm_LayeredDiffuseRGBAInput t31_rgba) { qcm_LayeredDiffuseAmbientInputs result_struct = {front_irradiance, entity48_rgba, effective_entity_k16, scene7_x, t31_rgba}; return result_struct; }struct qcm_LayeredDiffuseMainInputs {
    qcm_LayeredDiffuseRGBInput direction; // original scene82.xyz, not renormalized
    qcm_LayeredDiffuseScalarInput control_w; // original scene82.w
    qcm_LayeredDiffuseRGBInput radiance_rgb; // ordinary scene83.xyz
    qcm_LayeredDiffuseScalarInput exposure; // original scene30.x
    qcm_LayeredDiffuseI32Input smoothness_mode; // original scene85.x integer lane
    qcm_LayeredDiffuseScalarInput smoothness_multiplier; // original scene85.z
    qcm_LayeredDiffuseRGBInput visibility_rgb; // %9518..20, required only for control>=0
    qcm_LayeredDiffuseRGBAInput t31_rgba; // native t31/s3 LOD0 at signed main UV
};
qcm_LayeredDiffuseMainInputs qcm_LayeredDiffuseMainInputs_make(qcm_LayeredDiffuseRGBInput direction, qcm_LayeredDiffuseScalarInput control_w, qcm_LayeredDiffuseRGBInput radiance_rgb, qcm_LayeredDiffuseScalarInput exposure, qcm_LayeredDiffuseI32Input smoothness_mode, qcm_LayeredDiffuseScalarInput smoothness_multiplier, qcm_LayeredDiffuseRGBInput visibility_rgb, qcm_LayeredDiffuseRGBAInput t31_rgba) { qcm_LayeredDiffuseMainInputs result_struct = {direction, control_w, radiance_rgb, exposure, smoothness_mode, smoothness_multiplier, visibility_rgb, t31_rgba}; return result_struct; }qcm_LayeredDiffuseMaterial qcm_layered_diffuse_material_failure(uint issues) {
    return qcm_LayeredDiffuseMaterial_make(issues, ((uint4)(0u)), 0u,
        ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)),
        0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
}
qcm_LayeredDiffuseContribution qcm_layered_diffuse_contribution_failure(uint issues) {
    return qcm_LayeredDiffuseContribution_make(issues, false, ((float3)(0.0)));
}
uint qcm_layered_diffuse_scalar_issues(qcm_LayeredDiffuseScalarInput input) {
    if (!input.provided) { return qcm_layered_diffuse_issue_missing_input; }
    if (!qcm_skin_lighting_finite(input.value)) { return qcm_layered_diffuse_issue_nonfinite; }
    return 0u;
}
uint qcm_layered_diffuse_rgb_issues(qcm_LayeredDiffuseRGBInput input) {
    if (!input.provided) { return qcm_layered_diffuse_issue_missing_input; }
    if (!qcm_skin_lighting_finite3(input.value)) { return qcm_layered_diffuse_issue_nonfinite; }
    return 0u;
}
uint qcm_layered_diffuse_rgba_issues(qcm_LayeredDiffuseRGBAInput input) {
    if (!input.provided) { return qcm_layered_diffuse_issue_missing_input; }
    if (!qcm_skin_lighting_finite4(input.value)) { return qcm_layered_diffuse_issue_nonfinite; }
    return 0u;
}

// F4390–4410. Reuse the original per-channel saturated Cd/F0 split, not surface_lit F0.g.
qcm_LayeredDiffuseSplit qcm_layered_diffuse_split(qcm_LayeredDiffuseRGBInput rgb, qcm_LayeredDiffuseScalarInput encoded_s) {
    uint issues = qcm_layered_diffuse_rgb_issues(rgb) | qcm_layered_diffuse_scalar_issues(encoded_s);
    if (issues != 0u) { return qcm_LayeredDiffuseSplit_make(issues, ((float3)(0.0)), ((float3)(0.0))); }
    qcm_skin_f586_lod0_DiffuseF0 split = qcm_skin_f586_lod0_diffuse_f0(rgb.value, encoded_s.value);
    if (!qcm_skin_lighting_finite3(split.diffuse) || !qcm_skin_lighting_finite3(split.f0)) {
        return qcm_LayeredDiffuseSplit_make(qcm_layered_diffuse_issue_numeric_domain, ((float3)(0.0)), ((float3)(0.0)));
    }
    return qcm_LayeredDiffuseSplit_make(0u, split.diffuse, split.f0);
}

// Supported single-layer local branches. Shader/layout identity is caller-owned;
// children carry their own parameter values rather than an observed word tuple.
// F1013–1015 count, F1373–1589/F3058/F3093 mark induction, F2119–2174/F2621–2709 side.
qcm_LayeredDiffuseMaterial qcm_layered_diffuse_material(qcm_LayeredDiffuseProfileInputs profile, qcm_LayeredDiffuseMaterialInputs input) {
    if (!profile.original_loop_count.provided ||
        !profile.raw_r8.provided || !profile.runtime_flags.provided ||
        !profile.layer_flags.provided || !profile.layer_exec.provided ||
        !profile.r86_z.provided ||
        !profile.overlay_qualification.provided || !profile.local_enable.provided) {
        return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_missing_input);
    }
    if ((profile.runtime_flags.value & 1u) != 0u) {
        return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_classification);
    }
    uint flags = profile.layer_flags.value;
    // Basic colour and GA normal, no emissive/height/tint-mask/remap producers.
    // R8.y3/4/22 and layer flags13 have no separate reads in this F323 PS;
    // layer flags10 affect later-layer weighting, bypassed at count1.
    uint unsupported = (1u<<9u)|(1u<<11u)|(1u<<12u)|(1u<<15u)|(1u<<18u)|(1u<<19u)|(1u<<21u)|(1u<<28u)
        |(1u<<29u)|(1u<<30u)|(1u<<31u);
    bool local_supported = (flags & ((1u<<7u)|(1u<<8u))) == ((1u<<7u)|(1u<<8u))
        && (flags & unsupported) == 0u && (profile.raw_r8.value.x & (1u<<17u)) == 0u;
    // Packet storage is authenticated by the current-file provider. Physical
    // byte count, first address and stride are not shader arithmetic inputs.
    // The actual loop entry is EXEC13; unrelated execution bits do not
    // define a material class. Producer/operation scopes are checked separately.
    if (profile.original_loop_count.value != 1u || (profile.layer_exec.value & (1u << 13u)) == 0u ||
        !local_supported ||
        profile.overlay_qualification.value != qcm_layered_diffuse_overlay_qualified_neutral) {
        return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_material_branch);
    }
    // F11456–11466: original local enable0 OR raw R8.x bit28 disables local loop.
    // An active uncaptured local list is unsupported, never silently assigned D0.
    if (profile.local_enable.value != 0 && (profile.raw_r8.value.x & 0x10000000u) == 0u) {
        return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_control);
    }
    uint input_issues = qcm_layered_diffuse_rgb_issues(input.cd) |
        qcm_layered_diffuse_rgb_issues(input.f0) | qcm_layered_diffuse_rgb_issues(input.normal) |
        qcm_layered_diffuse_scalar_issues(input.occlusion) | qcm_layered_diffuse_scalar_issues(input.coverage) |
        qcm_layered_diffuse_scalar_issues(input.roughness_filtered) |
        qcm_layered_diffuse_scalar_issues(input.aux_diffuse) |
        qcm_layered_diffuse_scalar_issues(input.extra_diffuse) |
        qcm_layered_diffuse_scalar_issues(input.film_amount);
    if (input_issues != 0u) { return qcm_layered_diffuse_material_failure(input_issues); }
    if (input.aux_diffuse.value != 0.0 || input.extra_diffuse.value != 0.0 || input.film_amount.value != 0.0) {
        return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_material_branch);
    }
    if (any(input.cd.value < ((float3)(0.0))) || any(input.cd.value > ((float3)(1.0))) ||
        any(input.f0.value < ((float3)(0.0))) || any(input.f0.value > ((float3)(1.0))) ||
        input.occlusion.value < 0.0 || input.occlusion.value > 1.0 ||
        input.coverage.value < 0.0 || input.coverage.value > 1.0 || input.roughness_filtered.value <= 0.0) {
        return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_range);
    }
    float h_amount = 0.0;
    if ((profile.layer_flags.value & 0x20000u) != 0u) {
        // Original F2152/F2156 and F2647-F2657 consume the low half only,
        // and bypass it entirely when the amount branch is disabled.
        if (!profile.r90_w.provided) {
            return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_missing_input);
        }
        precise float shape = float2(f16tof32((profile.r90_w.value) & 65535u), f16tof32((profile.r90_w.value) >> 16u)).x;
        if (!qcm_skin_lighting_finite(shape)) {
            return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_nonfinite);
        }
        if (shape != 0.0) {
            return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_material_branch);
        }
        uint side_issues = qcm_layered_diffuse_rgba_issues(input.side_rgba);
        if (side_issues != 0u) { return qcm_layered_diffuse_material_failure(side_issues); }
        precise float gain = float(profile.r86_z.value >> 24u) * asfloat(0x3b808081u);
        // F2630: flags24 chooses literal1; current flags select the sample.
        precise float side_r = select((profile.layer_flags.value & 0x01000000u) != 0u, 1.0, input.side_rgba.value.x);
        h_amount = gain * side_r; // F2650: gain THEN sampled R, including gain0 record.
        if (!qcm_skin_lighting_finite(gain) || !qcm_skin_lighting_finite(h_amount)) {
            return qcm_layered_diffuse_material_failure(qcm_layered_diffuse_issue_numeric_domain);
        }
    }
    // Disabled amount or low-half0 gives the original h_material0; unused
    // upper-half bits do not qualify this numeric output.
    // EXEC22clear carries mark0 through the verified one-iteration loop.
    return qcm_LayeredDiffuseMaterial_make(0u, profile.raw_r8.value, profile.runtime_flags.value,
        input.cd.value, input.f0.value, input.normal.value, input.occlusion.value,
        input.coverage.value, input.roughness_filtered.value, h_amount, 0.0, 0.0);
}

// F1016–1024/F7587–7588. Reconstructed position is an explicit original endpoint.
qcm_LayeredDiffuseView qcm_layered_diffuse_view(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseRGBInput reconstructed_position) {
    uint issues = material.issues | qcm_layered_diffuse_rgb_issues(reconstructed_position);
    if (issues != 0u) { return qcm_LayeredDiffuseView_make(issues, ((float3)(0.0)), 0.0, 0.0); }
    qcm_SkinLightRGB away = qcm_skin_lighting_normalize(reconstructed_position.value);
    if (away.issues != 0u) { return qcm_LayeredDiffuseView_make(away.issues, ((float3)(0.0)), 0.0, 0.0); }
    precise float nv_raw = dot(material.normal, -away.value);
    if (!qcm_skin_lighting_finite(nv_raw)) {
        return qcm_LayeredDiffuseView_make(qcm_layered_diffuse_issue_numeric_domain, ((float3)(0.0)), 0.0, 0.0);
    }
    return qcm_LayeredDiffuseView_make(0u, away.value, nv_raw, qcm_skin_lighting_sat(nv_raw));
}

// Native t31 sampling is caller-owned. This exports exact ambient LUT coordinates.
qcm_LayeredDiffuseUV qcm_layered_diffuse_ambient_lut_uv(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseView view) {
    uint issues = material.issues | view.issues;
    if (issues != 0u) { return qcm_LayeredDiffuseUV_make(issues, ((float2)(0.0))); }
    qcm_SkinLightUV uv = qcm_skin_lighting_view_lut_uv(view.nv, material.roughness_filtered);
    return qcm_LayeredDiffuseUV_make(uv.issues, uv.value);
}

// F10872–10939/F10964–10975. Only f323 forward D; no back term or skin fullambient.
qcm_LayeredDiffuseContribution qcm_layered_diffuse_ambient(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseView view, qcm_LayeredDiffuseAmbientInputs input) {
    if (material.issues != 0u) { return qcm_layered_diffuse_contribution_failure(material.issues); }
    if ((material.raw_r8.z & 0x100000u) != 0u) {
        return qcm_LayeredDiffuseContribution_make(0u, false, ((float3)(0.0)));
    }
    uint issues = view.issues | qcm_layered_diffuse_rgb_issues(input.front_irradiance) |
        qcm_layered_diffuse_rgba_issues(input.entity48_rgba) |
        qcm_layered_diffuse_scalar_issues(input.effective_entity_k16) |
        qcm_layered_diffuse_scalar_issues(input.scene7_x) |
        qcm_layered_diffuse_rgba_issues(input.t31_rgba);
    if (issues != 0u) { return qcm_layered_diffuse_contribution_failure(issues); }
    qcm_SkinLightEnergy energy = qcm_skin_lighting_energy(input.t31_rgba.provided, input.t31_rgba.value, material.f0);
    qcm_SkinLightScalar cd = qcm_skin_lighting_ambient_cd(view.nv, material.roughness_filtered, 0.0);
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0 - view.nv), asuint(material.h_material));
    uint kernel_issues = energy.issues | cd.issues;
    if (kernel_issues != 0u) { return qcm_layered_diffuse_contribution_failure(kernel_issues); }
    if (h_kernel.issues != 0u) {
        return qcm_layered_diffuse_contribution_failure(qcm_layered_diffuse_issue_numeric_domain);
    }
    precise float3 entity_difference = input.entity48_rgba.value.xyz - ((float3)(1.0));
    precise float3 entity_scaled = entity_difference * input.entity48_rgba.value.w;
    precise float3 entity_response = entity_scaled + ((float3)(1.0));
    precise float k16_plus_one = input.effective_entity_k16.value + 1.0;
    precise float3 front_base = k16_plus_one * entity_response;
    precise float3 front_remaining = ((float3)(1.0)) - front_base;
    precise float3 front_scaled = input.scene7_x.value * front_remaining;
    precise float3 front_correction = front_scaled + front_base;
    precise float add_scale = input.scene7_x.value * input.effective_entity_k16.value;
    precise float3 front_add = add_scale * entity_response;
    precise float h = asfloat(h_kernel.value_word) * material.h_amount;
    precise float remain = 1.0 - h;
    precise float ee = remain * energy.remainder;
    precise float3 coefficient0 = cd.value * front_correction;
    precise float3 coefficient = ((float3)(0.0)) + coefficient0; // qualified original extraDiffuse0
    precise float3 irradiated = coefficient * input.front_irradiance.value;
    precise float3 attenuated = irradiated * ee;
    precise float3 added = attenuated + front_add;
    precise float3 diffuse = added * material.coverage;
    if (!qcm_skin_lighting_finite3(entity_difference) || !qcm_skin_lighting_finite3(entity_scaled) ||
        !qcm_skin_lighting_finite3(entity_response) || !qcm_skin_lighting_finite(k16_plus_one) ||
        !qcm_skin_lighting_finite3(front_base) || !qcm_skin_lighting_finite3(front_remaining) ||
        !qcm_skin_lighting_finite3(front_scaled) || !qcm_skin_lighting_finite3(front_correction) ||
        !qcm_skin_lighting_finite(add_scale) || !qcm_skin_lighting_finite3(front_add) ||
        !qcm_skin_lighting_finite(h) || !qcm_skin_lighting_finite(remain) || !qcm_skin_lighting_finite(ee) ||
        !qcm_skin_lighting_finite3(coefficient0) || !qcm_skin_lighting_finite3(coefficient) ||
        !qcm_skin_lighting_finite3(irradiated) || !qcm_skin_lighting_finite3(attenuated) ||
        !qcm_skin_lighting_finite3(added) || !qcm_skin_lighting_finite3(diffuse)) {
        return qcm_layered_diffuse_contribution_failure(qcm_layered_diffuse_issue_numeric_domain);
    }
    return qcm_LayeredDiffuseContribution_make(0u, true, diffuse);
}

// F11069–11080/F11277–11281. Signed rawNL; actual SamplerState retains native clamp mode.
qcm_LayeredDiffuseUV qcm_layered_diffuse_main_lut_uv(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseRGBInput direction, qcm_LayeredDiffuseI32Input mode, qcm_LayeredDiffuseScalarInput multiplier) {
    uint issues = material.issues | qcm_layered_diffuse_rgb_issues(direction);
    if (issues != 0u) { return qcm_LayeredDiffuseUV_make(issues, ((float2)(0.0))); }
    if (!mode.provided) { return qcm_LayeredDiffuseUV_make(qcm_layered_diffuse_issue_missing_input, ((float2)(0.0))); }
    float scale = 1.0;
    if (mode.value != 2) {
        uint multiplier_issues = qcm_layered_diffuse_scalar_issues(multiplier);
        if (multiplier_issues != 0u) { return qcm_LayeredDiffuseUV_make(multiplier_issues, ((float2)(0.0))); }
        scale = multiplier.value;
    }
    precise float smoothness = scale * (1.0 - material.roughness_filtered);
    precise float raw_nl = dot(direction.value, material.normal);
    qcm_SkinLightUV uv = qcm_skin_lighting_main_lut_uv(raw_nl, smoothness);
    return qcm_LayeredDiffuseUV_make(uv.issues, uv.value);
}

// F10977–11159/F11357–11382. Main contribution only; original incoming add below.
qcm_LayeredDiffuseContribution qcm_layered_diffuse_main(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseView view, qcm_LayeredDiffuseMainInputs input) {
    if (material.issues != 0u) { return qcm_layered_diffuse_contribution_failure(material.issues); }
    uint control_issues = qcm_layered_diffuse_scalar_issues(input.control_w);
    if (control_issues != 0u) { return qcm_layered_diffuse_contribution_failure(control_issues); }
    if (input.control_w.value < -1.0) {
        return qcm_LayeredDiffuseContribution_make(0u, false, ((float3)(0.0)));
    }
    if ((material.raw_r8.y & 0x40000u) != 0u) {
        return qcm_LayeredDiffuseContribution_make(0u, false, ((float3)(0.0)));
    }
    float3 visibility = ((float3)(1.0));
    if (input.control_w.value >= 0.0) {
        uint visibility_issues = qcm_layered_diffuse_rgb_issues(input.visibility_rgb);
        if (visibility_issues != 0u) { return qcm_layered_diffuse_contribution_failure(visibility_issues); }
        visibility = input.visibility_rgb.value;
    }
    if (min(visibility.x, min(visibility.y, visibility.z)) < asfloat(0x38800000u)) {
        return qcm_LayeredDiffuseContribution_make(0u, false, ((float3)(0.0)));
    }
    uint issues = view.issues | qcm_layered_diffuse_rgb_issues(input.direction) |
        qcm_layered_diffuse_rgb_issues(input.radiance_rgb) | qcm_layered_diffuse_scalar_issues(input.exposure) |
        qcm_layered_diffuse_rgba_issues(input.t31_rgba);
    if (issues != 0u) { return qcm_layered_diffuse_contribution_failure(issues); }
    if (!input.smoothness_mode.provided) {
        return qcm_layered_diffuse_contribution_failure(qcm_layered_diffuse_issue_missing_input);
    }
    float scale = 1.0;
    if (input.smoothness_mode.value != 2) {
        uint multiplier_issues = qcm_layered_diffuse_scalar_issues(input.smoothness_multiplier);
        if (multiplier_issues != 0u) { return qcm_layered_diffuse_contribution_failure(multiplier_issues); }
        scale = input.smoothness_multiplier.value;
    }
    precise float smoothness = scale * (1.0 - material.roughness_filtered);
    qcm_SkinLightRGB light_half = qcm_skin_lighting_normalize(input.direction.value - view.away);
    if (light_half.issues != 0u) { return qcm_layered_diffuse_contribution_failure(light_half.issues); }
    precise float vh = dot(-view.away, light_half.value);
    precise float raw_nl = dot(input.direction.value, material.normal);
    precise float nl = qcm_skin_lighting_sat(raw_nl);
    precise float nh = abs(dot(material.normal, light_half.value));
    if (!qcm_skin_lighting_finite(smoothness) || !qcm_skin_lighting_finite(vh) ||
        !qcm_skin_lighting_finite(raw_nl) || !qcm_skin_lighting_finite(nh)) {
        return qcm_layered_diffuse_contribution_failure(qcm_layered_diffuse_issue_numeric_domain);
    }
    // Original micro-occlusion scalar chain; no specular lobe/selfVisibility path.
    qcm_SkinLightScalar micro_rcp = qcm_skin_lighting_rcp_bits(1.0 - material.occlusion);
    if (micro_rcp.issues != 0u) { return qcm_layered_diffuse_contribution_failure(micro_rcp.issues); }
    precise float nl2 = nl * nl;
    precise float micro_input = nl2 * micro_rcp.value;
    precise float micro = qcm_skin_lighting_sat(micro_input) * nl;
    qcm_SkinLightScalar cd = qcm_skin_lighting_direct_cd(smoothness, abs(view.nv_raw), nh, vh, raw_nl, 0.0);
    qcm_SkinLightEnergy energy = qcm_skin_lighting_energy(input.t31_rgba.provided, input.t31_rgba.value, material.f0);
    qcm_SkinCachedNumericResult h_kernel = qcm_skin_cached_fresnel_word(asuint(1.0 - vh), asuint(material.h_material));
    uint kernel_issues = cd.issues | energy.issues;
    if (kernel_issues != 0u) { return qcm_layered_diffuse_contribution_failure(kernel_issues); }
    if (h_kernel.issues != 0u) {
        return qcm_layered_diffuse_contribution_failure(qcm_layered_diffuse_issue_numeric_domain);
    }
    precise float h = asfloat(h_kernel.value_word) * material.h_amount;
    precise float remain = 1.0 - h;
    precise float3 radiance = input.exposure.value * input.radiance_rgb.value; // F11006–11008 scalar first
    precise float3 incident = radiance * visibility; // F11357–11359
    precise float weight0 = energy.remainder * micro; // F11360
    precise float weight = weight0 * remain; // F11361
    precise float3 colored = cd.value * incident; // F11362/64/66: cd before incident
    precise float3 pre_cap = colored * weight; // F11363/65/67
    precise float3 capped = min(pre_cap, ((float3)(32255.0))); // F11368–11370
    precise float3 diffuse = capped * material.coverage; // F11380–11382
    if (!qcm_skin_lighting_finite(nl2) || !qcm_skin_lighting_finite(micro_input) ||
        !qcm_skin_lighting_finite(micro) || !qcm_skin_lighting_finite(h) ||
        !qcm_skin_lighting_finite(remain) || !qcm_skin_lighting_finite3(radiance) ||
        !qcm_skin_lighting_finite3(incident) || !qcm_skin_lighting_finite(weight0) ||
        !qcm_skin_lighting_finite(weight) || !qcm_skin_lighting_finite3(colored) ||
        !qcm_skin_lighting_finite3(pre_cap) || !qcm_skin_lighting_finite3(capped) ||
        !qcm_skin_lighting_finite3(diffuse)) {
        return qcm_layered_diffuse_contribution_failure(qcm_layered_diffuse_issue_numeric_domain);
    }
    return qcm_LayeredDiffuseContribution_make(0u, true, diffuse);
}

// F11383–11385/F11453–11455. Disabled main selects ambient without an invented +0.
// Material qualification already established original local loop inactive.
qcm_LayeredDiffuseIncoming qcm_layered_diffuse_incoming(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseContribution ambient, qcm_LayeredDiffuseContribution main) {
    uint issues = material.issues | ambient.issues | main.issues;
    if (issues != 0u) { return qcm_LayeredDiffuseIncoming_make(issues, ((float3)(0.0))); }
    if (!main.enabled) { return qcm_LayeredDiffuseIncoming_make(0u, ambient.value); }
    precise float3 value = main.value + ambient.value;
    if (!qcm_skin_lighting_finite3(value)) {
        return qcm_LayeredDiffuseIncoming_make(qcm_layered_diffuse_issue_numeric_domain, ((float3)(0.0)));
    }
    return qcm_LayeredDiffuseIncoming_make(0u, value);
}

// F12655–12667/F12737–12739/F12763–12780. ONLY ordinary independent Target1.
// R8.z bit13 and deferred flags affect Target0 only, not this D or its literal alpha0.
qcm_LayeredDiffuseTarget1 qcm_layered_diffuse_target1(qcm_LayeredDiffuseMaterial material, qcm_LayeredDiffuseIncoming incoming, qcm_LayeredDiffuseScalarInput entity_scale) {
    uint issues = material.issues | incoming.issues | qcm_layered_diffuse_scalar_issues(entity_scale);
    if (issues != 0u) { return qcm_LayeredDiffuseTarget1_make(issues, ((float4)(0.0))); }
    if ((material.runtime_flags & 1u) != 0u) {
        return qcm_LayeredDiffuseTarget1_make(qcm_layered_diffuse_issue_classification, ((float4)(0.0)));
    }
    precise float3 scaled = entity_scale.value * incoming.value;
    precise float3 sqrt_cd = sqrt(material.cd);
    precise float2 rg = scaled.xy * sqrt_cd.xy;
    precise float b = sqrt_cd.z * scaled.z; // F12667 preserves source operand order
    precise float3 pre_cap = float3(rg, b);
    precise float3 capped = min(pre_cap, ((float3)(32255.0)));
    if (!qcm_skin_lighting_finite3(scaled) || !qcm_skin_lighting_finite3(sqrt_cd) ||
        !qcm_skin_lighting_finite3(pre_cap) || !qcm_skin_lighting_finite3(capped)) {
        return qcm_LayeredDiffuseTarget1_make(qcm_layered_diffuse_issue_numeric_domain, ((float4)(0.0)));
    }
    bool blocked = material.mark >= 1.0;
    precise float3 selected = select(blocked, ((float3)(0.0)), capped);
    return qcm_LayeredDiffuseTarget1_make(0u, float4(selected, 0.0));
}