// Preserve whole-u32 wrapping atomics and the original packed-bin OLD words.
uint eyelash_packed_add(uint word, uint value) {
    uint previous;
    InterlockedAdd(engine_preparation_packed_bins[word], value, previous);
    return previous;
}
void eyelash_cutoff_min(uint pixel, uint cutoff) {
    uint previous;
    InterlockedMin(engine_preparation_overflow_cutoff[pixel], cutoff, previous);
}
// File validity and exact uploaded source mips are shared services.
bool eyelash_local_images_ready() {
    return engine_color_has_source_mip(0u) && engine_normal_has_source_mip(0u)
        && engine_coverage_has_source_mip(0u) && engine_side_has_source_mip(0u)
        && engine_gate_has_source_mip(0u);
}
bool eyelash_global_images_ready() {
    return engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain()
        && engine_thin_film_has_source_mip(0u) && engine_thin_film_has_source_mip_chain();
}
// Bounded c1 source; construction is separate from native GPU acceptance.
// Native c1 record/pass contract; explicit runtime qualifications default to0.
// C1 surface/lighting/alpha are never replaced with PS7af/f586 routines.
// Current file operands use engine_source_record_validated. Source-derived
// constant COLOR is checked by the generic geometry contract. Native locator,
// draw tables and material pool publication remain typed Unobserved statuses;
// file projection does not claim a native GPU record. UV/aux/frame inputs retain
// their independent unresolved producer boundaries.

qcm_EyelashC1Record eyelash_record() {
    return qcm_EyelashC1Record_make(1u, engine_source_record_validated(),
        params.c8, params.r85, params.r86, params.r87, params.r88, params.r89,
        params.r90, params.r91, params.r92, params.r93);
}

SurfaceEyelashC1Attributes evaluate_material(Surface s) {
    SurfaceEyelashC1Attributes a = (SurfaceEyelashC1Attributes)0;
    a.record = eyelash_record();
    qcm_EyelashUv uv = qcm_eyelash_c1_file_layer_uv_without_instance_override(a.record,
        s.uv, params.scene_time);
    // Declared selected-native-mip/explicitLOD0 preview policy, not recovered
    // dynamic s9/s11 implicitLOD. Direct native views bypass debug toggles.
    qcm_EyelashFileSamples samples = qcm_EyelashFileSamples_make(31u,
        color_texture.SampleLevel(color_sampler, uv.layer_uv, 0.0),
        normal_texture.SampleLevel(normal_sampler, uv.layer_uv, 0.0),
        coverage_texture.SampleLevel(coverage_sampler, uv.layer_uv, 0.0).r,
        gate_texture.SampleLevel(gate_sampler, s.uv, 0.0).r,
        side_texture.SampleLevel(side_sampler, uv.layer_uv, 0.0).a);
    a.layer = qcm_eyelash_c1_file_layer(a.record, samples, qcm_layer_color(s.color, params.r85.x, 0u));
    a.normal = qcm_eyelash_c1_normal_frame(s.raw_world_normal,
        s.world_tangent.xyz, s.world_tangent.w, s.front_facing, params.c8.y,
        a.layer.normal_xy_p2232, params.excluded_overlays_qualification_ready == 1.0);
    a.status = a.layer.status;
    a.status.issues |= uv.status.issues | a.normal.status.issues;
    if (!uv.status.supported || !a.normal.status.supported ||
        !eyelash_local_images_ready() || params.sampler_policy_ready != 1.0 ||
        params.no_instance_uv_override_qualification_ready != 1.0 ||
        params.excluded_overlays_qualification_ready != 1.0) {
        a.status.issues |= qcm_eyelash_issue_unresolved;
    }
    a.status.supported = a.status.issues == 0u;
    return a;
}

struct EyelashCompletedLocal {
    qcm_EyelashStatus status;
    float3 f0;
    float3 additive_p3875;
    float3 color_p5718;
    float g_p5721;
    float p5722;
    float p5723;
    float p5724;
    float p5725;
    float p5150;
    float3 transmission_p5144;
};

// Newly transcribed material-owned plain path, not authored material endpoints.
// Native decoded instance RGB comes from main words218/219; opacity uses the
// SAME219 high-half separately. Original overlays/UV/wet/scene chroma must be
// explicitly excluded for this file-preview path. INITIAL class p848 bit0
// selects color p3923..25; FINAL p3978 remains separate downstream.
EyelashCompletedLocal eyelash_completed_main_local(SurfaceEyelashC1Attributes a) {
    EyelashCompletedLocal r = (EyelashCompletedLocal)0;
    r.status = a.status;
    r.status.supported = false;
    if (!a.status.supported || params.main_instance_ready != 1.0 ||
        params.main_initial_classification_ready != 1.0 ||
        params.main_color_flags_ready != 1.0 || params.main_additive_inputs_ready != 1.0 ||
        !engine_source_record_validated()) {
        r.status.issues |= qcm_eyelash_issue_unresolved;
    }
    precise float3 instance_rgb = float3(qcm_eyelash_half(params.main_instance_color_opacity_words.x & 65535u), qcm_eyelash_half(params.main_instance_color_opacity_words.x >> 16u), qcm_eyelash_half(params.main_instance_color_opacity_words.y & 65535u));
    if (!qcm_eyelash_finite3(instance_rgb)) { r.status.issues |= qcm_eyelash_issue_domain; }
    // The file projection has no prefix texture replacement or completed
    // angular-transmission producer. Emission is independently an unsupported
    // operation in the provider contract; no captured prefix tuple qualifies it.
    if ((params.c8.x & 0x80000000u) != 0u || (params.c8.y & 0x00400000u) != 0u) {
        r.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (r.status.issues != 0u) { return r; }
    // Actual r85.x bit9 clear selects native2175..77 zero ->2751..53 ->2954..56.
    // Preserve the optional INSTANCE multiplier source3007..3023. p190/p201
    // are independently provided original raw selector words, not guessed flags.
    uint p222 = params.main_additive_selector_words_p190_p201.x & 31u;
    uint p224 = params.main_additive_selector_words_p190_p201.y & (1u << p222);
    bool p225 = p224 != 0u;
    precise float3 p3021 = ((float3)(0.0));
    if (p225 && asfloat(params.prefix77_word.w) == 0.0) {
        precise float3 packed_rgb = qcm_eyelash_packed3(params.main_instance_extra_words_p220_p221.x);
        precise float packed_scale = qcm_eyelash_half(params.main_instance_extra_words_p220_p221.y & 65535u);
        if (!qcm_eyelash_finite3(packed_rgb) || !qcm_eyelash_finite(packed_scale)) {
            r.status.issues |= qcm_eyelash_issue_domain;
            return r;
        }
        precise float3 first_product = packed_rgb * ((float3)(0.0)); //3014/16/18
        p3021 = first_product * packed_scale; //3015/17/19
    }
    precise float3 p3872 = instance_rgb * a.layer.color_p2141_rgb; // p2980..82
    qcm_EyelashDiffuseF0 albedo = qcm_eyelash_c1_diffuse_f0(p3872,
        a.layer.encoded_s_p2144, a.layer.g_source_p2231, true);
    if (!albedo.status.supported) { r.status.issues |= albedo.status.issues; return r; }
    precise float p3921 = p3872.x + 0.0; // original p2802 phi, prefix sign branch clear
    precise float p3922 = dot(albedo.diffuse_p3901, qcm_eyelash_luma709());
    bool initial_class = (params.main_initial_classification_word & 1u) != 0u;
    precise float3 p3935 = albedo.diffuse_p3901;
    if (initial_class) { p3935 = float3(p3921, p3922, 1.0); }
    if ((params.main_cb24_x_word & 16u) != 0u) {
        p3935 = max(albedo.diffuse_p3901, ((float3)(p3921)));
    }
    r.f0 = albedo.f0_p3910;
    r.additive_p3875 = p3021; //3021..23 ->3875..77; overlays excluded
    r.color_p5718 = p3935;
    r.g_p5721 = albedo.smoothness_p3913;
    r.p5722 = a.layer.micro_shadow_p2234;
    r.p5723 = a.layer.side_p2289;
    r.p5724 = a.layer.side_p2294;
    r.p5725 = select((params.r85.y & 131072u) != 0u, 1.0, 0.0); // p2379
    r.p5150 = a.layer.side_p2295;
    r.transmission_p5144 = ((float3)(0.0)); // actual selected p3918..20 ->5144..46
    r.status.supported = qcm_eyelash_finite3(p3872) && qcm_eyelash_finite3(p3935);
    if (!r.status.supported) { r.status.issues |= qcm_eyelash_issue_domain; }
    return r;
}

struct EyelashPrefixScalars {
    qcm_EyelashStatus status;
    float material_scalar;
    float source_target;
    float retained_scalar;
};

// Own MAIN p2873..2905 and PREP p1943..1975 have this proved expression shape.
// Inputs are independently supplied, including each original instance pair.
// Prefix5@112.R and prefix constant36@56.xy remain material-owned inputs.
// Only actual c8.y bit2/bit1 on, c8.z bit28 on/mode3 is admitted initially.
EyelashPrefixScalars eyelash_prefix_scalars(bool resolved, float native_sample_r, float raw_tw, float2 instance_pair, float cb23_x) {
    EyelashPrefixScalars r = (EyelashPrefixScalars)0;
    r.status.external_requirements = qcm_eyelash_external_frame_branches;
    if (!resolved) { r.status.issues |= qcm_eyelash_issue_unresolved; }
    precise float2 native_xy = asfloat(params.prefix36_word.xy);
    // Material-owned scalar coefficients are read from the current native record.
    if ((params.c8.y & 6u) != 6u || (params.c8.z & 0x10000000u) == 0u ||
        ((params.c8.x >> 7u) & 7u) != 3u) {
        r.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (!qcm_eyelash_finite2(native_xy) || !qcm_eyelash_finite2(instance_pair) ||
        !qcm_eyelash_finite(cb23_x) || !qcm_eyelash_unit(native_sample_r) ||
        !qcm_eyelash_finite(raw_tw)) {
        r.status.issues |= qcm_eyelash_issue_domain;
    }
    if (r.status.issues != 0u) { return r; }
    precise float reference = select(native_xy.x >= 0.0, native_xy.x, cb23_x);
    precise float delta = instance_pair.x - cb23_x;
    precise float with_reference = delta + reference;
    precise float scaled = with_reference * instance_pair.y;
    precise float offset = scaled + cb23_x;
    precise float weight = native_xy.y * instance_pair.y;
    precise float texture_product = weight * native_sample_r;
    r.material_scalar = texture_product + offset; // main2904/prep1974
    r.source_target = raw_tw; // actual mode3: main2758->2914/prep1868->1984
    r.retained_scalar = clamp(1.0 - instance_pair.y, 0.0, 1.0); //2905/1975
    r.status.supported = qcm_eyelash_finite(r.material_scalar) && qcm_eyelash_finite(r.retained_scalar);
    if (!r.status.supported) { r.status.issues |= qcm_eyelash_issue_domain; }
    return r;
}

qcm_EyelashFrameCoefficients eyelash_coefficients() {
    return qcm_EyelashFrameCoefficients_make(params.frame_coefficients_ready == 1.0,
        params.cb23.y, params.cb23.z, params.cb23.w,
        params.cb24.y, params.cb24.z, params.cb24.w,
        params.cb25.x, params.cb25.y, params.cb25.z);
}

qcm_EyelashCoverage eyelash_coverage(SurfaceEyelashC1Attributes a, bool prep) {
    qcm_EyelashCoverageInputs inputs = (qcm_EyelashCoverageInputs)0;
    inputs.auxiliary_resolved = params.excluded_overlays_qualification_ready == 1.0;
    inputs.auxiliary_enabled = false; // separately declared excluded auxiliary
    if (prep) {
        inputs.instance_resolved = params.prep_instance_ready == 1.0;
        inputs.instance_opacity_word = params.prep_instance_opacity_word;
        inputs.flags_word = params.prep_instance_flags_word;
    } else {
        inputs.instance_resolved = params.main_instance_ready == 1.0;
        inputs.instance_opacity_word = params.main_instance_color_opacity_words.y;
        inputs.flags_word = params.main_instance_flags_word;
    }
    return qcm_eyelash_c1_continuous_coverage(a.layer.raw_tw_p2758, inputs);
}

bool eyelash_vbt_configuration() {
    // Declared uint transport flags. Scalar/H0 preview excludes bits2/4,
    // chroma, RGB density and water consistently with its independent resolve.
    if (preparation_params.vbt_configuration_ready != 1.0 ||
        preparation_params.overdraw_counter_disabled_ready != 1.0 ||
        params.chroma_enabled != 0.0 || params.normalize_chroma != 0.0) {
        return false;
    }
    uint flags = preparation_params.vbt_flags;
    precise float3 abc = preparation_params.log_depth_abc;
    return qcm_vbt_dense_configuration(64u, flags) &&
        (flags & (32u | 20u | 192u)) == 0u && qcm_eyelash_finite3(abc) &&
        qcm_eyelash_finite(preparation_params.depth_units_scale) &&
        preparation_params.depth_units_scale > 0.0;
}

float eyelash_depth(float3 world) {
    // Explicit shared preview units, not original reciprocal clipW recovery.
    return engine_view_depth(world) * preparation_params.depth_units_scale;
}

void fs_preparation(VertexOutput input, bool face : SV_IsFrontFace) {
    Surface s = engine_surface(input, face);
    SurfaceEyelashC1Attributes a = evaluate_material(s); // independently rasterized PREP inputs
    qcm_EyelashCoverage coverage = eyelash_coverage(a, true);
    if (!a.status.supported || !coverage.status.supported ||
        params.prep_geometry_view_ready != 1.0 || !engine_source_record_validated()) {
        discard;
    }
    precise float own_nv = clamp(dot(a.normal.world_normal, s.view_dir), 0.0, 1.0);
    // Own prefix bit22 clear selects2608..10 zero ->3676..78. Source qualification
    // excludes replacements; there is no main A/energy/numeric response here.
    qcm_EyelashLightingVector transmission = qcm_eyelash_c1_preparation_transmission(
        a.status.supported && engine_source_record_validated() &&
        params.prep_geometry_view_ready == 1.0 && params.excluded_overlays_qualification_ready == 1.0,
        params.c8.y, params.c8.z, a.normal.world_normal, s.view_dir, ((float3)(0.0)));
    qcm_EyelashOrdinaryPrepAlpha ordinary = qcm_eyelash_c1_prep_ordinary_alpha(coverage,
        qcm_EyelashOrdinaryPrepAlphaInputs_make((params.c8.z & 0x00100000u) == 0u,
        transmission.status.supported, transmission.value));
    if (!transmission.status.supported || !ordinary.status.supported) { discard; }
    precise float prefix_sample = prefix_scalar_texture.SampleLevel(prefix_scalar_sampler, s.uv, 0.0).r;
    EyelashPrefixScalars prefix = eyelash_prefix_scalars(params.prep_prefix_instance_ready == 1.0 &&
        engine_prefix_scalar_has_source_mip(0u) && engine_prefix_scalar_has_source_mip_chain() && params.frame_coefficients_ready == 1.0,
        prefix_sample, a.layer.raw_tw_p2758, params.prep_prefix_instance_pair, params.cb23.x);
    bool global_branch = (params.prep_classification_word & 1u) != 0u;
    qcm_EyelashPrepFrameAlpha frame_alpha = qcm_eyelash_c1_prep_global_alpha(qcm_EyelashPrepFrameAlphaInputs_make(
        params.prep_classification_ready == 1.0, params.prep_classification_word,
        ordinary.status.supported, ordinary.ordinary_alpha_p4183,
        prefix.status.supported, own_nv, prefix.retained_scalar,
        prefix.material_scalar, a.layer.scalar_p2149,
        engine_source_record_validated(), params.c8.x,
        prefix.status.supported, prefix.source_target,
        params.prep_media_ready == 1.0, params.prep_raw_media_p5462, eyelash_coefficients()));
    if (!frame_alpha.status.supported || (global_branch && !frame_alpha.affine_evaluated)) { discard; }
    // Complete helper recomputes own groups and adds CONTRIBUTION5498 once;
    // it never consumes final5501 as ordinary or as another contribution.
    qcm_EyelashPrepAlpha alpha = qcm_eyelash_c1_preparation_alpha(coverage, qcm_EyelashPrepAlphaInputs_make(
        (params.c8.z & 0x00100000u) == 0u, transmission.status.supported,
        transmission.value, params.prep_classification_ready == 1.0,
        global_branch, frame_alpha.global_contribution_p5498));
    qcm_EyelashPrepOptical optical = qcm_eyelash_c1_preparation_optical(alpha);
    precise float depth = eyelash_depth(s.world_position);
    precise float log_argument = depth * preparation_params.log_depth_abc.x + preparation_params.log_depth_abc.y;
    if (!a.status.supported || !coverage.status.supported || !ordinary.status.supported ||
        !frame_alpha.status.supported || (global_branch && !frame_alpha.affine_evaluated) ||
        !alpha.status.supported || !optical.status.supported || !eyelash_vbt_configuration() ||
        !qcm_eyelash_finite(depth) || !qcm_eyelash_finite(log_argument) || !(log_argument > 0.0)) {
        discard;
    }
    if (!alpha.contributes_before_depth_bins) { return; }
    // Existing public qcm_vbt_prepass_deposit domain; rejection, not a native
    // universal alpha range or clamp. Own optical can cover a wider log domain.
    if (alpha.final_alpha_p5501 < 0.0 || alpha.final_alpha_p5501 > 1.0) { discard; }
    precise float z = qcm_vbt_log_depth(depth, preparation_params.log_depth_abc);
    // Only deposit/packing uses shared proved mathematical primitive. Own c1
    // optical helper has established the actual log domain and skip before this.
    qcm_VbtDeposit deposit = qcm_vbt_prepass_deposit(alpha.final_alpha_p5501, z, 64u);
    if (!deposit.enabled) { return; }
    uint2 grid = engine_preparation_extent.grid.xy;
    uint2 pixel = ((uint2)(input.clip_position.xy));
    if (any(pixel >= grid)) { discard; }
    uint flat = pixel.y * grid.x + pixel.x;
    uint old0 = eyelash_packed_add(flat * 16u + deposit.groups.x, deposit.combined);
    uint old1 = old0;
    if (!deposit.same_group) {
        old1 = eyelash_packed_add(flat * 16u + deposit.groups.y, deposit.v1);
    }
    uint cutoff = qcm_vbt_overflow_candidate(deposit, old0, old1, 64u);
    if (cutoff < 64u) { eyelash_cutoff_min(flat, cutoff); }
}

struct EyelashLightingAccumulation {
    qcm_EyelashStatus status;
    float3 specular;
    float3 diffuse;
    float selected_response_p12528;
};

EyelashLightingAccumulation eyelash_selected_lighting(Surface s, EyelashCompletedLocal local, qcm_EyelashLightingMaterial material, qcm_EyelashLightingFrame geometry, qcm_EyelashViewEnergy energy, qcm_EyelashCoverage coverage, float2 coarse_nv, float3 unit_geometric) {
    EyelashLightingAccumulation r = (EyelashLightingAccumulation)0;
    r.status.issues = local.status.issues | material.status.issues | geometry.status.issues | energy.energy.status.issues | coverage.status.issues;
    if (!local.status.supported || !material.status.supported || !geometry.status.supported || !energy.energy.status.supported ||
        !coverage.status.supported || params.light_selection_ready != 1.0) {
        r.status.issues |= qcm_eyelash_issue_unresolved;
        return r;
    }
    qcm_EyelashSpatialResponse spatial = qcm_eyelash_c1_spatial_response(params.instance_lighting_records_ready == 1.0,
        params.volume_p9324, params.volume_p9329, params.cb196_xyz,
        s.world_position, unit_geometric, params.cb8,
        params.instance_record_p9306, params.instance_record_p9310);
    qcm_EyelashLightingScalar frame_h = qcm_eyelash_c1_frame_power_parameter(params.frame_power_inputs_ready == 1.0,
        coarse_nv, params.instance_record_p9308, params.cb7.y, params.cb7.z);
    if (!spatial.status.supported || !frame_h.status.supported) {
        r.status.issues |= spatial.status.issues | frame_h.status.issues | qcm_eyelash_issue_unresolved;
        return r;
    }
    // h is distinct FRAME9427, not material +0. Native-producing input words
    // are not recovered here: subtraction/derivatives are declared preview
    // arithmetic; cached local function alone has the compiler-backed word proof.
    qcm_EyelashCachedNumericResult factor = qcm_eyelash_cached_frame_factor_word(asuint(1.0 - geometry.nv_p6494),
        asuint(frame_h.value));
    if (factor.issues != 0u) { r.status.issues |= qcm_eyelash_issue_domain; return r; }
    qcm_EyelashViewResponse view = qcm_eyelash_c1_view_response_h0(geometry, material, energy,
        qcm_EyelashViewResponseInputs_make(spatial.status.supported && frame_h.status.supported &&
        params.reflected_radiance_ready == 1.0 && local.status.supported,
        params.instance_record_p9313, params.instance_record_p9318,
        spatial.p9389, spatial.p9390, params.cb7.x,
        frame_h.status.supported && factor.issues == 0u, asfloat(factor.value_word),
        params.reflected_radiance_p9302, local.additive_p3875,
        coverage.completed_coverage));
    r.status.issues |= spatial.status.issues | frame_h.status.issues | view.status.issues;
    if (factor.issues != 0u) { r.status.issues |= qcm_eyelash_issue_domain; }
    if (!material.status.supported || !geometry.status.supported || !energy.energy.status.supported ||
        !coverage.status.supported || !spatial.status.supported || !frame_h.status.supported ||
        !view.status.supported || params.light_selection_ready != 1.0) {
        r.status.issues |= qcm_eyelash_issue_unresolved;
    }
    if (r.status.issues != 0u) { return r; }
    r.specular = view.specular_p9634;
    r.diffuse = view.diffuse_p9637;
    // Bounded explicit ordered list: at most one original directional, then at
    // most one original local record. Selection/count is not inferred from0.
    if (params.directional_enabled == 1.0) {
        // The source body's shadow selector must be resolved before selecting
        // this branch.11913=min11911,min11911,11911;12528 selects that scalar.
        if (params.directional_ready != 1.0 || !qcm_eyelash_finite(params.directional_shadow_p11911)) {
            r.status.issues |= qcm_eyelash_issue_unresolved;
            return r;
        }
        precise float p11912 = min(params.directional_shadow_p11911, params.directional_shadow_p11911);
        precise float p11913 = min(params.directional_shadow_p11911, p11912);
        if (p11913 < asfloat(0x38800000u)) {
            r.status.issues |= qcm_eyelash_issue_unresolved;
            return r; // selected original light body is inconsistent with skip
        }
        qcm_EyelashLightGeometry shape = qcm_eyelash_c1_directional_geometry(geometry, material,
            qcm_EyelashDirectionalGeometryInputs_make(params.directional_ready == 1.0,
            params.directional_vector_p9653, params.directional_threshold_p9673,
            params.directional_abs_width_p9674, params.directional_smoothness_p9680));
        qcm_EyelashLightingScalar diffuse = qcm_eyelash_c1_direct_diffuse_shape(geometry, material, shape);
        qcm_EyelashSpecularDistribution distribution = qcm_eyelash_c1_specular_distribution(geometry, shape,
            params.indirect_inputs_ready == 1.0, params.native_p6412, params.cb724_x);
        qcm_EyelashLightingScalar magnitude = qcm_eyelash_c1_specular_magnitude(distribution,
            params.directional_ready == 1.0, qcm_eyelash_c1_directional_width_term(params.directional_p9672));
        precise float2 ab = brdf_energy_texture.SampleLevel(brdf_energy_sampler, qcm_eyelash_c1_energy_lut_uv(shape.raw_nl, shape.effective_smoothness), 0.0).rg;
        // Actual file film0 is source-selected, not a neutral texture replacement.
        // Reject film-on until all distinct native coordinates are wired.
        qcm_EyelashLightingEnergy light_energy = qcm_eyelash_c1_sampled_energy(eyelash_global_images_ready(),
            material.f0_p5712, ab, material.p5723, false, ((float3)(0.0)));
        qcm_EyelashLightingVector fresnel = qcm_eyelash_c1_fresnel(material, shape, false, ((float3)(0.0)));
        qcm_EyelashLightResponse response = qcm_eyelash_c1_directional_response_h0(material, shape,
            diffuse, magnitude, fresnel, light_energy, energy,
            qcm_EyelashLightRadianceInputs_make(params.directional_ready == 1.0,
            params.directional_radiance, params.directional_visibility, coverage.completed_coverage));
        r.status.issues |= response.status.issues;
        if (!response.status.supported) { r.status.issues |= qcm_eyelash_issue_unresolved; return r; }
        r.specular = r.specular + response.specular_contribution;
        r.diffuse = r.diffuse + response.diffuse_contribution;
        r.selected_response_p12528 = p11913;
    } else if (params.directional_enabled != 0.0) { r.status.issues |= qcm_eyelash_issue_unresolved; return r; }
    if (params.local_enabled == 1.0) {
        qcm_EyelashLightGeometry shape = qcm_eyelash_c1_local_geometry(geometry, material,
            qcm_EyelashLocalGeometryInputs_make(params.local_light_ready == 1.0,
            params.local_p12676, params.local_p12682, s.world_position,
            params.local_p12658, params.local_p12680, params.local_p12668));
        qcm_EyelashLightingScalar diffuse = qcm_eyelash_c1_direct_diffuse_shape(geometry, material, shape);
        qcm_EyelashSpecularDistribution distribution = qcm_eyelash_c1_specular_distribution(geometry, shape,
            params.indirect_inputs_ready == 1.0, params.native_p6412, params.cb724_x);
        qcm_EyelashLightingScalar magnitude = qcm_eyelash_c1_specular_magnitude(distribution, params.local_light_ready == 1.0,
            qcm_eyelash_c1_local_width_term(params.local_p12680, shape.local_width_p13898));
        precise float2 ab = brdf_energy_texture.SampleLevel(brdf_energy_sampler, qcm_eyelash_c1_energy_lut_uv(shape.raw_nl, shape.effective_smoothness), 0.0).rg;
        qcm_EyelashLightingEnergy light_energy = qcm_eyelash_c1_sampled_energy(eyelash_global_images_ready(),
            material.f0_p5712, ab, material.p5723, false, ((float3)(0.0)));
        qcm_EyelashLightingVector fresnel = qcm_eyelash_c1_fresnel(material, shape, false, ((float3)(0.0)));
        qcm_EyelashLightResponse response = qcm_eyelash_c1_local_response_h0(material, shape, diffuse,
            magnitude, fresnel, light_energy, energy,
            qcm_EyelashLightRadianceInputs_make(params.local_light_ready == 1.0,
            params.local_radiance, params.local_visibility, coverage.completed_coverage),
            params.local_p12680, shape.local_axis_squared_p12782);
        r.status.issues |= response.status.issues;
        if (!response.status.supported) { r.status.issues |= qcm_eyelash_issue_unresolved; return r; }
        r.specular = r.specular + response.specular_contribution;
        r.diffuse = r.diffuse + response.diffuse_contribution;
    } else if (params.local_enabled != 0.0) { r.status.issues |= qcm_eyelash_issue_unresolved; return r; }
    if (params.excluded_post_light_ray_qualification_ready != 1.0) {
        r.status.issues |= qcm_eyelash_issue_unresolved;
        return r;
    }
    r.status.supported = qcm_eyelash_finite3(r.specular) && qcm_eyelash_finite3(r.diffuse);
    if (!r.status.supported) { r.status.issues |= qcm_eyelash_issue_domain; }
    return r;
}

struct EyelashMrtOutput {
    float4 target0 : SV_Target0;
    float3 target1 : SV_Target1;
    // No third native c1 output. The separate physical H attachment is only
    // isolated-zero-cleared by renderer, with no shader producer in this group.
};
EyelashMrtOutput EyelashMrtOutput_make(float4 target0, float3 target1) { EyelashMrtOutput result_struct = {target0, target1}; return result_struct; }

EyelashMrtOutput fs_accumulation(VertexOutput input, bool face : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface_at_sample(input, face, sample_index);
    SurfaceEyelashC1Attributes a = evaluate_material(s);
    EyelashCompletedLocal local = eyelash_completed_main_local(a);
    precise float3 unit_geometric = qcm_eyelash_c1_source_normalize(a.normal.signed_raw_geometric_normal);
    // Compute coarse derivatives before any nonuniform discard, at the original
    // unit geometric normal boundary, not final mapped normal's derivatives.
    precise float3 dx = ddx_coarse(unit_geometric);
    precise float3 dy = ddy_coarse(unit_geometric);
    qcm_EyelashStatus domain = qcm_eyelash_c1_lighting_h0_support(a.record,
        engine_source_record_validated(),
        asuint(a.layer.side_p2290), params.c8.z, params.cached_c1_numeric_profile_ready == 1.0);
    qcm_EyelashLightingScalar roughness = qcm_eyelash_c1_geometry_roughness(params.main_geometry_view_ready == 1.0,
        local.g_p5721, a.normal.signed_raw_geometric_normal, dx, dy, params.cb2_9_z);
    qcm_EyelashLightingFrame geometry = qcm_eyelash_c1_lighting_frame(domain,
        local.status.supported && roughness.status.supported && params.main_geometry_view_ready == 1.0,
        a.normal.world_normal, s.view_dir, -s.view_dir, roughness.value);
    precise float2 coarse_nv = float2(ddx_coarse(geometry.nv_p6494), ddy_coarse(geometry.nv_p6494));
    if (!a.status.supported || !local.status.supported || !domain.supported ||
        !roughness.status.supported || !geometry.status.supported) { discard; }
    qcm_EyelashIndirectResponse indirect = qcm_eyelash_c1_indirect_response(geometry, local.status.supported,
        local.f0, local.color_p5718, local.p5722,
        qcm_EyelashIndirectInputs_make(params.indirect_inputs_ready == 1.0 && params.main_classification_ready == 1.0,
        params.selfvis_p95, params.selfvis_direction_p280, params.highlight_p99,
        params.irradz_p262, unit_geometric, params.cb30_x, params.cb30_w,
        params.native_p6412, params.cb724_x, params.cb724_w, params.main_classification_word));
    if (!indirect.status.supported) { discard; }
    qcm_EyelashLightingMaterial material = qcm_eyelash_c1_completed_lighting_material(domain,
        local.status.supported && indirect.status.supported,
        indirect.f0_p5712_and_p6492, indirect.diffuse_p6717, local.color_p5718,
        a.layer.side_p2291_rgb, local.p5722, local.p5723, local.p5724, local.p5725, local.p5150);
    if (!material.status.supported) { discard; }
    precise float2 ab = brdf_energy_texture.SampleLevel(brdf_energy_sampler, qcm_eyelash_c1_energy_lut_uv(geometry.nv_p6494, 1.0 - geometry.roughness_p6453), 0.0).rg;
    qcm_EyelashViewEnergy energy = qcm_eyelash_c1_view_energy(eyelash_global_images_ready(),
        material.f0_p5712, ab, material.p5723, false, ((float3)(0.0)));
    if (!energy.energy.status.supported) { discard; }
    qcm_EyelashMainQA qa = qcm_eyelash_c1_main_qa_h0(geometry, material, energy,
        local.status.supported, params.c8.y, local.transmission_p5144);
    qcm_EyelashCoverage coverage = eyelash_coverage(a, false);
    if (!qa.status.supported || !coverage.status.supported) { discard; }
    qcm_EyelashOrdinaryMainAlpha ordinary = qcm_eyelash_c1_main_ordinary_alpha(coverage,
        qcm_EyelashOrdinaryMainAlphaInputs_make(domain.supported, qa.status.supported, qa.q_p9591, qa.a_p9555));
    if (!ordinary.status.supported) { discard; }
    EyelashLightingAccumulation lighting = eyelash_selected_lighting(s, local, material, geometry, energy, coverage, coarse_nv, unit_geometric);
    if (!lighting.status.supported) { discard; }
    qcm_EyelashPostLightTint tinted = qcm_eyelash_c1_post_light_tint(lighting.status.supported && params.instance_radiance_scale_ready == 1.0,
        lighting.specular, lighting.diffuse, local.color_p5718, params.instance_scale_p14865);
    if (!tinted.status.supported) { discard; }
    precise float3 incoming_rgb = tinted.specular_p14867 + tinted.diffuse_p14908;
    // Authored scene-boundary operator, NOT recovered original149xx..172xx fog:
    // retain dependence on both computed material RGB and ordinary alpha.
    // Inscatter is explicitly per-unit incoming ordinary alpha, not arbitrary RGB.
    precise float3 scene_rgb = params.authored_scene_attenuation * incoming_rgb +
        params.authored_scene_inscatter_per_alpha * ordinary.ordinary_alpha_p14880;
    bool scene_ready = params.authored_scene_operator_ready == 1.0 && tinted.status.supported &&
        ordinary.status.supported && qcm_eyelash_finite3(params.authored_scene_attenuation) &&
        qcm_eyelash_finite3(params.authored_scene_inscatter_per_alpha) && qcm_eyelash_finite3(scene_rgb);
    precise float prefix_sample = prefix_scalar_texture.SampleLevel(prefix_scalar_sampler, s.uv, 0.0).r;
    EyelashPrefixScalars prefix = eyelash_prefix_scalars(params.main_prefix_instance_ready == 1.0 &&
        engine_prefix_scalar_has_source_mip(0u) && engine_prefix_scalar_has_source_mip_chain() && params.frame_coefficients_ready == 1.0,
        prefix_sample, a.layer.raw_tw_p2758, params.main_prefix_instance_pair, params.cb23.x);
    precise float geometric_visibility = min(1.0, clamp(dot(params.selfvis_p95 * params.selfvis_direction_p280,
        unit_geometric), 0.0, 1.0));
    bool global_branch = (params.main_classification_word & 1u) != 0u;
    qcm_EyelashMainFrameAlpha global_alpha = qcm_eyelash_c1_main_global_alpha(qcm_EyelashMainFrameAlphaInputs_make(
        params.main_classification_ready == 1.0, params.main_classification_word,
        ordinary.status.supported, ordinary.ordinary_alpha_p14880,
        prefix.status.supported && params.indirect_inputs_ready == 1.0 &&
        lighting.status.supported && params.instance_radiance_scale_ready == 1.0,
        geometry.nv_p6494, geometric_visibility, params.instance_scale_p14865,
        lighting.diffuse.z, prefix.material_scalar, a.layer.scalar_p2149,
        prefix.retained_scalar, lighting.selected_response_p12528,
        engine_source_record_validated(), params.c8.x,
        prefix.status.supported, prefix.source_target,
        params.main_media_ready == 1.0, params.main_raw_media_p16762, eyelash_coefficients()));
    if (!global_alpha.status.supported || (global_branch && !global_alpha.affine_evaluated)) { discard; }
    // Pass ORDINARY alpha; terminal branch composes17285 once, not17298 again.
    qcm_EyelashFinalFrame final_frame = qcm_eyelash_c1_final_frame_branch(scene_ready,
        scene_rgb, ordinary.ordinary_alpha_p14880, global_branch,
        global_alpha.status.supported && global_alpha.affine_evaluated,
        params.c8.x, global_alpha.global_factor_p17271, prefix.source_target, params.cb25.y);
    precise float depth = eyelash_depth(s.world_position);
    precise float log_argument = depth * preparation_params.log_depth_abc.x + preparation_params.log_depth_abc.y;
    if (!a.status.supported || !local.status.supported || !roughness.status.supported ||
        !material.status.supported || !coverage.status.supported || !ordinary.status.supported ||
        !lighting.status.supported || !global_alpha.status.supported || !final_frame.status.supported ||
        final_frame.discard_requested || !eyelash_vbt_configuration() ||
        params.water_disabled_qualification_ready != 1.0 || params.isolated_zero_h_ready != 1.0 ||
        !qcm_eyelash_finite(depth) || !qcm_eyelash_finite(log_argument) || !(log_argument > 0.0)) {
        discard;
    }
    precise float z = qcm_vbt_log_depth(depth, preparation_params.log_depth_abc);
    precise float2 ratio = ((float2)(engine_preparation_extent.grid.xy)) / ((float2)(engine_preparation_extent.viewport.xy));
    uint2 pixel = ((uint2)(input.clip_position.xy * ratio));
    if (any(pixel >= engine_preparation_extent.grid.xy)) { discard; }
    qcm_VbtSampleCoordinates coordinates = qcm_vbt_sample_coordinates(pixel, z, 64u, 1.0 / ((float2)(engine_preparation_extent.grid.xy)));
    precise float3 integral = engine_preparation_integral.SampleLevel(engine_preparation_volume_sampler, float3(coordinates.uv, coordinates.z), 0.0).rgb;
    // Water branch expressly excluded; actual class/missing water is not guessed.
    uint flags = preparation_params.vbt_flags;
    if ((flags & 192u) != 0u) { discard; }
    precise float3 k = qcm_vbt_terminal_k(integral, coordinates.z, 64u, depth,
        params.main_classification_word, 0.0, flags, 0.0);
    qcm_EyelashNativeMrt mrt = qcm_eyelash_c1_native_mrt_tail(final_frame, true, k, params.c8.z);
    if (!mrt.status.supported || mrt.discard_requested) { discard; }
    return EyelashMrtOutput_make(mrt.target0, mrt.target1_rgb);
}