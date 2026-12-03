// Complete value records precede their forward-used material functions.
struct Hair2e3cDiffuseMrtOutput {
    float3 source : SV_Target0;
    float3 diffuse : SV_Target1;
    float4 auxiliary_rgba : SV_Target2;
    float2 auxiliary_rg : SV_Target3;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
struct Hair2e3cFullResult {
    uint issues; float4 source; float4 diffuse;
    float4 auxiliary_rgba; float2 auxiliary_rg;
};
bool hair_local_source_ready();
bool hair_brdf_source_ready();
bool hair_noise_source_ready();
bool hair_full_source_ready();
qcm_mask_Result hair_mask(Surface s);
uint evaluate_coverage(Surface s, SurfaceLitAttributes a);
SurfaceLitAttributes evaluate_material(Surface s);
qcm_Hair2e3cMaterialQualification hair_2e3c_qualification(Surface s, qcm_mask_Result mask);
qcm_Hair2e3cMainInputs hair_2e3c_main_inputs(bool lut_qualified, float4 lut);
Hair2e3cFullResult Hair2e3cFullResult_make(uint issues, float4 source, float4 diffuse, float4 auxiliary_rgba, float2 auxiliary_rg);
Hair2e3cFullResult hair_2e3c_full_failure(uint issues);
Hair2e3cFullResult hair_2e3c_full_material(Surface s, qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cFrame basis, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry shared_main, qcm_Hair2e3cVec3Input position_input, bool native_sample, float4 c, float4 n, float4 side_value, float4 control_value, float current_coarse_dx_nv, float current_coarse_dy_nv, bool ambient_sample, float4 ambient_lut, bool main_sample, float4 main_lut, qcm_Hair2e3cVec3 incoming_d, qcm_Hair2e3cVec3 shared_front, qcm_Hair2e3cSharedMainCoat shared_main_coat);
// Actual co-depth cell and atomic prior state remain distinct from authored inputs.
uint2 hair_2e3c_depth_dimensions() {
    uint width, height, levels;
    engine_scene_sample_depth.GetDimensions(0u, width, height, levels);
    return uint2(width, height);
}
uint hair_2e3c_status_count() {
    uint count, stride;
    engine_preparation_skin_status.GetDimensions(count, stride);
    return count;
}
uint hair_2e3c_status_or(uint word, uint flags) {
    uint previous;
    InterlockedOr(engine_preparation_skin_status[word], flags, previous);
    return previous;
}
// Source validity and mip residency are observed by the shared provider and
// renderer. They never certify an authored scene, SamplerState or native pass run.
bool hair_local_source_ready() {
    return engine_source_record_validated() && engine_color_has_source_mip(0u)
        && engine_normal_has_source_mip(0u) && engine_mask_has_source_mip(0u)
        && engine_side_has_source_mip(0u);
}
bool hair_brdf_source_ready() {
    return engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain();
}
bool hair_noise_source_ready() {
    return engine_mask_noise_has_source_mip(0u) && engine_mask_noise_has_source_mip_chain();
}
bool hair_full_source_ready() {
    // The original branch reads +176 EXEC20 before the control index +372.
    bool control_consumed = (params.r85.y & 1048576u) != 0u;
    return hair_local_source_ready() && hair_brdf_source_ready() && hair_noise_source_ready()
        && (!control_consumed || engine_control_has_source_mip(0u));
}
// Exact two-profile deb7 center-mask / 2e3c emissive_sample-D preview caller.
// Original prepass uint targets and native pass schedule are not reconstructed.
// Default mask readiness0 is the explicit old approximate cutout. Readiness1
// failures stay visible as a diagnostic primary and never become a D donor.
// s11 is explicitly the authored G!=0/M0 WRAP/MaxLOD0 branch; the provider
// requires one actual mip0 view. The game's runtime SamplerState choice is unknown.
qcm_mask_Result hair_mask(Surface s) {
    bool provided = params.mask_frame_ready == 1.0;
    bool center = s.center_clip_position_available && s.sample_index_available;
    qcm_mask_Profile profile = qcm_mask_deb7_profile(qcm_mask_Deb7ProfileInputs_make(
        qcm_mask_BoolInput_make(hair_local_source_ready(), true),
        qcm_mask_BoolInput_make(provided, center),
        qcm_mask_BoolInput_make(provided, params.mask_fade_qualification == 1u),
        qcm_mask_WordsInput_make(true, params.c8), qcm_mask_WordsInput_make(true, params.r85),
        qcm_mask_WordsInput_make(true, params.r86), qcm_mask_WordsInput_make(true, params.r89)));
    qcm_mask_UV uv = qcm_mask_deb7_uv(profile, qcm_mask_Vec2Input_make(provided, s.center_uv),
        qcm_mask_BoolInput_make(provided, center), qcm_mask_ScalarInput_make(provided, params.mask_time));
    // Fine derivatives and all implicit/gather samples execute before discard.
    // Invalid results carry issues; their uncomputed coordinates are only safe
    // resource-call placeholders and are never consumed as a valid material.
    precise float2 fine_x = ddx_fine(uv.value);
    precise float2 fine_y = ddy_fine(uv.value);
    qcm_mask_Taps taps = qcm_mask_four_tap_coordinates(uv,
        qcm_mask_Vec2Input_make(provided, fine_x), qcm_mask_Vec2Input_make(provided, fine_y),
        qcm_mask_BoolInput_make(provided, center), qcm_mask_ScalarInput_make(provided, params.mask_derivative_scale),
        qcm_mask_U32Input_make(provided, params.mask_packed_offsets));
    qcm_mask_Address address = qcm_mask_gather_address(profile,
        qcm_mask_Vec3Input_make(provided, float3(s.center_clip_position.xy, s.center_clip_position.w)),
        qcm_mask_BoolInput_make(provided, center), qcm_mask_Vec2Input_make(provided, params.mask_screen_scale),
        qcm_mask_ScalarInput_make(provided, params.mask_coordinate_scale),
        qcm_mask_ScalarInput_make(provided, params.mask_noise_phase),
        qcm_mask_ScalarInput_make(provided, params.mask_noise_gate));
    // DXIL ResRet lane0..3 and WGSL gather xyzw have the same tap order.
    // Original gather executes even for a nonpositive threshold gate.
    precise float4 gathered = mask_noise_texture.GatherRed(mask_noise_sampler, float3(engine_physical_uv(address.gather_uv, engine_mask_noise_metrics()), float(int(address.layer_u32))));
    qcm_mask_Thresholds thresholds = qcm_mask_thresholds(address,
        qcm_mask_Vec4Input_make(hair_noise_source_ready(), gathered),
        qcm_mask_BoolInput_make(provided, hair_noise_source_ready()));
    precise float m0 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv0, engine_mask_metrics()), 0.0).r;
    precise float m1 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv1, engine_mask_metrics()), 0.0).r;
    precise float m2 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv2, engine_mask_metrics()), 0.0).r;
    precise float m3 = mask_texture.SampleBias(mask_sampler, engine_physical_uv(taps.uv3, engine_mask_metrics()), 0.0).r;
    qcm_mask_Result result = qcm_mask_four_sample_result(taps, thresholds,
        qcm_mask_Vec4Input_make(hair_local_source_ready(), float4(m0, m1, m2, m3)),
        qcm_mask_BoolInput_make(provided, params.mask_sampler_qualification == 1u),
        qcm_mask_ScalarInput_make(params.mask_color_locator_zero_ready == 1.0, 1.0),
        qcm_mask_BoolInput_make(provided, params.mask_color_locator_zero_ready == 1.0));
    // The original nonzero locator endpoint is authored as one exact U32 word
    // shared across this primitive. It is not synthesized from absent mesh color.
    // Uniform producer transport supplies a constant original center endpoint;
    // active VS depth fade and PS dynamic fade remain unsupported qualifications.
    if (params.mask_color_producer_ready != 0.0) {
        if (params.mask_color_producer_ready != 1.0) {
            return qcm_mask_result_failure(qcm_mask_issue_qualification);
        }
        bool authored = params.mask_color_producer_ready == 1.0;
        qcm_mask_color_Profile color_profile = qcm_mask_color_profile(qcm_mask_color_ProfileInputs_make(
            qcm_mask_BoolInput_make(hair_local_source_ready(), true),
            qcm_mask_WordsInput_make(true, params.c8), qcm_mask_WordsInput_make(true, params.r85)));
        qcm_mask_color_VertexScalar vertex = qcm_mask_color_vertex_scalar(color_profile, qcm_mask_color_VertexInputs_make(
            qcm_mask_U32Input_make(authored, params.mask_color_locator),
            qcm_mask_BoolInput_make(authored, true),
            qcm_mask_U32Input_make(authored, params.mask_packed_color_word),
            qcm_mask_BoolInput_make(authored, true)));
        qcm_mask_color_CenterScalar scalar = qcm_mask_color_uniform_center_endpoint(vertex,
            qcm_mask_BoolInput_make(authored, true), qcm_mask_BoolInput_make(provided, center),
            qcm_mask_BoolInput_make(provided, params.mask_fade_qualification == 1u));
        result = qcm_mask_four_sample_result_general_scalar(taps, thresholds,
            qcm_mask_Vec4Input_make(hair_local_source_ready(), float4(m0, m1, m2, m3)),
            qcm_mask_BoolInput_make(provided, params.mask_sampler_qualification == 1u), scalar);
    }
    if (frame.light_count.z != 4u || !s.sample_index_available || s.sample_index >= 4u) {
        return qcm_mask_result_failure(result.issues | qcm_mask_issue_qualification);
    }
    return result;
}

uint evaluate_coverage(Surface s, SurfaceLitAttributes a) {
    qcm_mask_Result native = hair_mask(s);
    precise float legacy_x = ddx(a.opacity);
    precise float legacy_y = ddy(a.opacity);
    uint legacy = engine_coverage(a.opacity, legacy_x, legacy_y, params.engine_alpha_cutoff);
    if (params.mask_preview_ready == 0.0) { return legacy; }
    if (params.mask_preview_ready != 1.0 || !native.valid || native.issues != 0u) {
        // Failure is a visible diagnostic, not successful zero coverage.
        return 15u;
    }
    return native.coverage;
}

// Existing ordinary surface_lit primary, using its former Linear color view and
// former material mapping. This is not the original 2e3c S or D response.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    // Opt-in full mode cannot claim success through the ordinary surface_lit path.
    // This entry has no group3/b1 owner input. A successful full MRT+resolve
    // replaces this visible diagnostic; missing owner/failure keeps it visible.
    if (params.preview_full_material_ready != 0u) {
        a.albedo = ((float3)(0.0));
        a.emissive = float3(8.0, 0.0, 8.0);
        a.opacity = 1.0;
        return a;
    }
    precise float2 uv = s.uv * params.layer_uv.xy + params.layer_uv.zw;
    precise float4 c = sample_primary_color(uv);
    precise float4 n = sample_normal(uv);
    precise float3 tint = float3(float(params.r88.x & 255u), float((params.r88.x >> 8u) & 255u), float((params.r88.x >> 16u) & 255u)) / 255.0;
    a.albedo = ((((float3)(1.0)) + 1.0 * (tint * tint - ((float3)(1.0)))) * c.rgb) * params.color_factor.rgb;
    a.reflectance = (c.a * float(params.r86.x & 255u) + float((params.r86.x >> 8u) & 255u)) * 0.003921568393707275;
    a.smoothness = (n.r * float(params.r86.y & 255u) + float((params.r86.y >> 8u) & 255u)) * 0.003921568393707275;
    precise float strength = float((params.r86.y >> 16u) & 255u) * 0.003921568393707275;
    precise float u = 2.0 * (0.5 + (n.g - 0.5) * strength) - 1.0;
    precise float v = 2.0 * (0.5 + (n.a - 0.5) * strength) - 1.0;
    precise float2 xy0 = float2((u + v) * 0.5, (u - v) * 0.5);
    precise float3 local = float3(xy0, 1.0 - abs(xy0.x) - abs(xy0.y));
    precise float2 xy = local.xy * rsqrt(dot(local, local));
    a.normal = mat_apply_normal(s, normalize(float3(xy, 1.0 - 0.6000000238418579 * dot(xy, xy))), 1.0);
    a.occlusion = n.b;
    precise float2 legacy_uv = s.center_uv * params.layer_uv.xy + params.layer_uv.zw;
    a.opacity = sample_mask(legacy_uv).r;
    qcm_mask_Result native = hair_mask(s);
    if (params.mask_preview_ready != 0.0 &&
        (params.mask_preview_ready != 1.0 || !native.valid || native.issues != 0u)) {
        a.albedo = ((float3)(0.0));
        a.emissive = float3(8.0, 0.0, 8.0);
    }
    return a;
}

// Own 2e3c pure Target1 caller. Original VS runtime data is supplied at its
// named semantic endpoints; geometry/derivatives/depth are labelled preview.
qcm_Hair2e3cMaterialQualification hair_2e3c_qualification(Surface s, qcm_mask_Result mask) {
    bool authored = params.preview_diffuse_ready == 1.0 || params.preview_full_material_ready == 1u;
    bool identity = hair_local_source_ready();
    bool owner = params.preview_owner_domain_ready == 1.0 && params.mask_preview_ready == 1.0
        && mask.valid && mask.issues == 0u && s.sample_index_available;
    return qcm_hair_2e3c_material_qualification(qcm_Hair2e3cProfileInputs_make(
        qcm_Hair2e3cQualification_make(identity, identity),
        qcm_Hair2e3cWordInput_make(authored, params.original_loop_count),
        qcm_Hair2e3cWordsInput_make(identity, params.c8), qcm_Hair2e3cWordsInput_make(identity, params.r85),
        qcm_Hair2e3cWordsInput_make(identity, params.r86), qcm_Hair2e3cWordsInput_make(identity, params.r88),
        qcm_Hair2e3cWordsInput_make(identity, params.r89), qcm_Hair2e3cScalarInput_make(identity, select(params.preview_full_material_ready == 1u, asfloat(params.r9_words.z), params.r9.z)),
        qcm_Hair2e3cWordInput_make(authored, params.instance_prefix_flags),
        qcm_Hair2e3cWordInput_make(authored, params.layer_instance_flags),
        qcm_Hair2e3cWordInput_make(authored, params.scene24_flags),
        qcm_Hair2e3cIntInput_make(authored, params.local_enable),
        qcm_Hair2e3cQualification_make(authored, params.neutral_runtime_features == 1u),
        qcm_Hair2e3cQualification_make(authored, owner),
        qcm_Hair2e3cQualification_make(authored, params.cached_word_ready == 1.0),
        qcm_Hair2e3cWordInput_make(authored, params.cached_numeric_profile)));
}

// Main geometry intentionally does not consume the LUT. The first supplied
// t31 field below is unprovided only while acquiring its own exact main UV.
qcm_Hair2e3cMainInputs hair_2e3c_main_inputs(bool lut_qualified, float4 lut) {
    bool ready = params.main_ready == 1.0;
    return qcm_Hair2e3cMainInputs_make(
        qcm_Hair2e3cScalarInput_make(ready, params.main_control_w),
        qcm_Hair2e3cVec3Input_make(ready, params.main_direction),
        qcm_Hair2e3cVec3Input_make(ready, params.main_radiance),
        qcm_Hair2e3cScalarInput_make(ready, params.scene30_x),
        qcm_Hair2e3cIntInput_make(ready, params.main_smoothness_mode),
        qcm_Hair2e3cScalarInput_make(ready, params.main_smoothness_multiplier),
        qcm_Hair2e3cVec3Input_make(params.main_visibility_ready == 1.0, params.main_visibility),
        qcm_Hair2e3cQualification_make(params.main_visibility_ready == 1.0, params.main_visibility_ready == 1.0),
        qcm_Hair2e3cVec4Input_make(lut_qualified, lut), qcm_Hair2e3cQualification_make(lut_qualified, lut_qualified));
}



Hair2e3cDiffuseMrtOutput fs_hair_2e3c_diffuse_mrt(VertexOutputDual input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex, uint input_coverage : SV_Coverage) {
    Surface s = engine_surface_dual_at_sample(input, front_facing, sample_index);
    qcm_mask_Result mask = hair_mask(s);
    qcm_Hair2e3cMaterialQualification q = hair_2e3c_qualification(s, mask);
    bool frame_ready = params.frame_ready == 1.0 && s.sample_index_available;
    qcm_Hair2e3cUV uv = qcm_hair_2e3c_ordered_uv(q, qcm_Hair2e3cVec2Input_make(frame_ready, s.uv),
        qcm_Hair2e3cScalarInput_make(frame_ready, params.mask_time));
    // Implicit native texture samples and coarse derivatives remain outside
    // discard/ready branches. Failed coordinates are safe resource-call
    // placeholders; their payloads never become accepted material outputs.
    precise float4 c = color_texture.Sample(color_sampler, engine_physical_uv(uv.value, engine_color_metrics()));
    precise float4 n = normal_texture.Sample(normal_sampler, engine_physical_uv(uv.value, engine_normal_metrics()));
    // Implicit control samples are driven only by MATERIAL-UNIFORM mode/EXEC.
    // Never branch on mask.valid, emissive_sample coverage, plan.issues or asset readiness.
    precise float4 full_side_value = ((float4)(0.0));
    precise float4 full_control_value = ((float4)(0.0));
    if (params.preview_full_material_ready != 0u) {
        full_side_value = side_texture.Sample(side_sampler, engine_physical_uv(uv.value,engine_side_metrics()));
        if ((params.r85.y & 0x00100000u) != 0u) {
            full_control_value = control_texture.Sample(control_sampler, engine_physical_uv(uv.value,engine_control_metrics()));
        }
    }
    qcm_Hair2e3cFrame basis = qcm_hair_2e3c_frame(q, qcm_Hair2e3cFrameInputs_make(
        qcm_Hair2e3cVec3Input_make(frame_ready, s.raw_world_normal), qcm_Hair2e3cVec4Input_make(frame_ready, s.world_tangent),
        frame_ready, s.front_facing, qcm_Hair2e3cQualification_make(frame_ready, frame_ready)));
    bool native_sample = hair_local_source_ready() && params.local_sampler_ready == 1.0 && uv.issues == 0u;
    qcm_Hair2e3cLocalSurface surface = qcm_hair_2e3c_local_surface(q, basis, qcm_Hair2e3cLocalInputs_make(
        qcm_Hair2e3cVec4Input_make(native_sample, c), qcm_Hair2e3cVec4Input_make(native_sample, n),
        qcm_Hair2e3cQualification_make(native_sample, native_sample), qcm_Hair2e3cQualification_make(native_sample, native_sample),
        qcm_Hair2e3cVec3Input_make(params.instance_tint_ready == 1.0, params.instance_tint)));
    precise float3 coarse_x = ddx_coarse(basis.ng);
    precise float3 coarse_y = ddy_coarse(basis.ng);
    bool filter_ready = params.filter_ready == 1.0 && frame_ready;
    qcm_Hair2e3cFilter filtered_surface = qcm_hair_2e3c_filter(surface, basis, qcm_Hair2e3cFilterInputs_make(
        qcm_Hair2e3cVec3Input_make(filter_ready, coarse_x), qcm_Hair2e3cVec3Input_make(filter_ready, coarse_y),
        qcm_Hair2e3cScalarInput_make(filter_ready, params.camera9_z), qcm_Hair2e3cQualification_make(filter_ready, filter_ready)));
    bool view_ready = params.view_position_ready == 1.0;
    precise float3 position = (s.world_position - frame.camera_exposure.xyz) * params.position_units_scale;
    qcm_Hair2e3cVec3Input position_input = qcm_Hair2e3cVec3Input_make(view_ready, position);
    qcm_Hair2e3cView view = qcm_hair_2e3c_view(surface, position_input, qcm_Hair2e3cQualification_make(view_ready, view_ready));
    // Same actual source SAT Nv: derivatives are acquired before ANY discard.
    // Uniform source selection occurs only later; never execute derivatives in it.
    precise float current_coarse_dx_nv = ddx_coarse(view.nv);
    precise float current_coarse_dy_nv = ddy_coarse(view.nv);
    bool front_ready = params.front_ready == 1.0;
    qcm_Hair2e3cVec3 front = qcm_hair_2e3c_front_producer(surface, basis, qcm_Hair2e3cFrontInputs_make(
        qcm_Hair2e3cVec3Input_make(front_ready, params.selfvis0), qcm_Hair2e3cScalarInput_make(front_ready, params.selfvis1),
        qcm_Hair2e3cVec3Input_make(front_ready, params.irradz), qcm_Hair2e3cVec3Input_make(front_ready, params.highlight_dir_vis),
        qcm_Hair2e3cScalarInput_make(front_ready, params.scene42_y), qcm_Hair2e3cScalarInput_make(front_ready, params.scene30_x),
        qcm_Hair2e3cScalarInput_make(front_ready, params.scene30_y), qcm_Hair2e3cIntInput_make(front_ready, params.scene30_w),
        qcm_Hair2e3cIntInput_make(front_ready, params.scene724_x), qcm_Hair2e3cQualification_make(front_ready, front_ready)));
    bool probe_ready = params.probe_ready == 1.0;
    qcm_Hair2e3cScalar k16 = qcm_hair_2e3c_probe_k16(basis, position_input, qcm_Hair2e3cProbeInputs_make(
        qcm_Hair2e3cScalarInput_make(probe_ready, params.entity16),
        qcm_Hair2e3cVec4Input_make(probe_ready, params.probe_position_radius), probe_ready, params.probe_packed_position,
        qcm_Hair2e3cVec3Input_make(probe_ready, params.scene196_xyz), qcm_Hair2e3cVec4Input_make(probe_ready, params.scene8),
        qcm_Hair2e3cQualification_make(probe_ready, probe_ready)));
    qcm_Hair2e3cUV ambient_uv = qcm_hair_2e3c_ambient_lut_uv(view, filtered_surface);
    qcm_Hair2e3cMainGeometry geometry = qcm_hair_2e3c_main_geometry(q, surface, view, filtered_surface, hair_2e3c_main_inputs(false, ((float4)(0.0))));
    qcm_Hair2e3cUV main_uv = qcm_hair_2e3c_main_lut_uv(geometry);
    precise float4 ambient_lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(ambient_uv.value, engine_brdf_energy_metrics()), 0.0);
    precise float4 main_lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_uv.value, engine_brdf_energy_metrics()), 0.0);
    bool ambient_sample = hair_brdf_source_ready() && ambient_uv.issues == 0u;
    bool main_sample = hair_brdf_source_ready() && main_uv.issues == 0u;
    bool ambient_ready = params.ambient_ready == 1.0;
    qcm_Hair2e3cContribution ambient = qcm_hair_2e3c_ambient(q, surface, view, filtered_surface, front, k16, qcm_Hair2e3cAmbientInputs_make(
        qcm_Hair2e3cVec4Input_make(ambient_ready, params.entity48_rgba), qcm_Hair2e3cScalarInput_make(ambient_ready, params.scene7_x),
        qcm_Hair2e3cVec4Input_make(ambient_sample, ambient_lut), qcm_Hair2e3cQualification_make(ambient_sample, ambient_sample)));
    qcm_Hair2e3cMainWithCoat main_shared = qcm_hair_2e3c_main_with_coat(surface, view, geometry, hair_2e3c_main_inputs(main_sample, main_lut));
    qcm_Hair2e3cContribution main = main_shared.contribution;
    qcm_Hair2e3cVec3 incoming = qcm_hair_2e3c_incoming(q, ambient, main);
    Hair2e3cDiffuseMrtOutput output = (Hair2e3cDiffuseMrtOutput)0;
    uint bit = 1u << sample_index;
    output.coverage = mask.coverage & bit;
    output.depth = s.fragment_position.z;
    output.source = ((float3)(0.0));
    output.auxiliary_rgba = ((float4)(0.0));
    output.auxiliary_rg = ((float2)(0.0));
    if (params.preview_full_material_ready != 0u) {
        // Only reliable actual coverage/depth coordinates may record a failure.
        // A valid zero-coverage mask is not an input failure or material role.
        if (params.mask_preview_ready != 1.0 || !mask.valid || mask.issues != 0u
            || output.coverage == 0u || (input_coverage & bit) == 0u) { discard; }
        uint2 full_viewport = engine_preparation_extent.viewport.xy;
        uint2 full_grid = engine_preparation_extent.grid.xy;
        if (sample_index >= 4u || frame.light_count.z != 4u || any(full_viewport == ((uint2)(0u)))
            || any(full_viewport > ((uint2)(0x7fffffffu))) || any(full_grid != full_viewport * 2u)
            || full_grid.x > 0xffffffffu / full_grid.y || any(hair_2e3c_depth_dimensions() != full_grid)
            || !qcm_hair_2e3c_finite4(s.fragment_position) || any(s.fragment_position.xy < ((float2)(0.0)))
            || any(s.fragment_position.xy >= ((float2)(full_viewport)))) { discard; }
        uint2 full_pixel = ((uint2)(s.fragment_position.xy));
        uint2 full_cell = full_pixel * 2u + uint2(sample_index & 1u, sample_index >> 1u);
        uint full_word = full_cell.y * full_grid.x + full_cell.x;
        if (full_word >= hair_2e3c_status_count()) { discard; }
        precise float full_depth = engine_scene_sample_depth.Load(int3(((int2)(full_cell)), 0)).g;
        if (!qcm_hair_2e3c_finite(full_depth) || full_depth != s.fragment_position.z) { discard; }
        Hair2e3cFullResult full_result = hair_2e3c_full_material(s,q,basis,surface,filtered_surface,view,geometry,position_input,
            native_sample,c,n,full_side_value,full_control_value,current_coarse_dx_nv,current_coarse_dy_nv,ambient_sample,ambient_lut,main_sample,main_lut,incoming,front,main_shared.coat);
        // A qualified co-depth fragment with failed production must not be
        // hidden by an already-qualified owner's later resolve. Write issues
        // only: neither hair/D role nor color is produced by this branch.
        if (params.preview_full_material_ready != 1u || full_result.issues != 0u
            || params.preview_owner_domain_ready != 1.0 || !hair_brdf_source_ready()
            || params.position_units_scale <= 0.0 || !qcm_hair_2e3c_finite(params.position_units_scale)
            || any(params.color_factor != ((float4)(1.0)))) {
            // Different issue namespaces: map actual own missing_input only.
            // Invalid non1 ready always uses shared accumulation, never missing.
            bool full_missing = params.preview_full_material_ready == 1u &&
                (full_result.issues & qcm_hair_2e3c_issue_missing) != 0u;
            uint shared_issue = select(full_missing, 4096u, 1024u);
            hair_2e3c_status_or(full_word, shared_issue);
            discard;
        }
        // Complete tuple normal-replace; role records are not a winner election.
        // Only old0 or the complete hair+D pair with NO sticky issues is valid.
        uint full_old = hair_2e3c_status_or(full_word, 0x10000000u|0x40000000u);
        if (full_old != 0u && full_old != 0x50000000u) {
            hair_2e3c_status_or(full_word, 0x00800000u); discard;
        }
        output.source = full_result.source.xyz;
        output.diffuse = full_result.diffuse.xyz;
        output.auxiliary_rgba = full_result.auxiliary_rgba;
        output.auxiliary_rg = full_result.auxiliary_rg;
        return output;
    }

    qcm_Hair2e3cTarget1 terminal_result = qcm_hair_2e3c_terminal(surface, incoming,
        qcm_Hair2e3cScalarInput_make(params.entity_scale_ready == 1.0, params.entity_scale));
    if (params.mask_preview_ready != 1.0 || !mask.valid || mask.issues != 0u
        || output.coverage == 0u || (input_coverage & bit) == 0u || terminal_result.issues != 0u
        || params.preview_diffuse_ready != 1.0 || params.preview_owner_domain_ready != 1.0
        || !hair_brdf_source_ready() || params.position_units_scale <= 0.0
        || !qcm_hair_2e3c_finite(params.position_units_scale) || any(params.color_factor != ((float4)(1.0)))) { discard; }
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (sample_index >= 4u || frame.light_count.z != 4u || any(viewport == ((uint2)(0u)))
        || any(grid != viewport * 2u) || any(hair_2e3c_depth_dimensions() != grid)
        || !qcm_hair_2e3c_finite3(s.fragment_position.xyz) || any(s.fragment_position.xy < ((float2)(0.0)))
        || any(s.fragment_position.xy >= ((float2)(viewport)))) { discard; }
    uint2 pixel = ((uint2)(s.fragment_position.xy));
    uint2 cell = pixel * 2u + uint2(sample_index & 1u, sample_index >> 1u);
    uint word = cell.y * grid.x + cell.x;
    if (word >= hair_2e3c_status_count()) { discard; }
    precise float depth = engine_scene_sample_depth.Load(int3(((int2)(cell)), 0)).g;
    if (!qcm_hair_2e3c_finite(depth) || depth != s.fragment_position.z) { discard; }
    // Existing generic donor contract: a successful zero D is distinct from
    // missing/uncomputed D. Only this actual covered visible emissive_sample may write.
    uint old = hair_2e3c_status_or(word, 0x20000000u | 0x40000000u);
    // Status records the qualified role, not which color write wins. Valid
    // co-depth donors use normal blend-disabled Target1 replacement. Preserve
    // skin-owner and orphan-role rejection and every existing issue bit.
    bool previous_donor = (old & 0x20000000u) != 0u;
    bool previous_d_valid = (old & 0x40000000u) != 0u;
    if ((old & 0x80000000u) != 0u || previous_donor != previous_d_valid) {
        hair_2e3c_status_or(word, 0x800000u); discard;
    }
    output.diffuse = terminal_result.value.rgb;
    return output;
}

// Own full-material caller. Resource calls stay in the emissive_sample entry, never here.
// This is authored source-ordered preview composition, not native-frame recovery.

Hair2e3cFullResult Hair2e3cFullResult_make(uint issues, float4 source, float4 diffuse, float4 auxiliary_rgba, float2 auxiliary_rg) { Hair2e3cFullResult result_struct = {issues, source, diffuse, auxiliary_rgba, auxiliary_rg}; return result_struct; }Hair2e3cFullResult hair_2e3c_full_failure(uint issues) {
    return Hair2e3cFullResult_make(issues,((float4)(0.0)),((float4)(0.0)),((float4)(0.0)),((float2)(0.0)));
}
Hair2e3cFullResult hair_2e3c_full_material(Surface s, qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cFrame basis, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry shared_main, qcm_Hair2e3cVec3Input position_input, bool native_sample, float4 c, float4 n, float4 side_value, float4 control_value, float current_coarse_dx_nv, float current_coarse_dy_nv, bool ambient_sample, float4 ambient_lut, bool main_sample, float4 main_lut, qcm_Hair2e3cVec3 incoming_d, qcm_Hair2e3cVec3 shared_front, qcm_Hair2e3cSharedMainCoat shared_main_coat) {
    bool authored = params.preview_full_material_ready == 1u && params.full_semantic_ready == 1u;
    bool identity = hair_local_source_ready() && engine_source_record_validated();
    qcm_Hair2e3cQualification semantic = qcm_Hair2e3cQualification_make(authored,authored);
    qcm_Hair2e3cSQualification sq = qcm_hair_2e3c_s_qualification(base,qcm_Hair2e3cSProfileInputs_make(
        qcm_Hair2e3cWordsInput_make(identity,params.r85),qcm_Hair2e3cWordsInput_make(identity,params.r9_words),
        qcm_Hair2e3cWordsInput_make(identity,params.r10_words),qcm_Hair2e3cWordsInput_make(identity,params.r93_words),semantic));
    bool runtime_ready = authored && params.s_runtime_ready == 1u;
    bool sky_ready = runtime_ready && params.sky_word_ready == 1u;
    qcm_Hair2e3cSRuntime runtime = qcm_hair_2e3c_s_runtime(qcm_Hair2e3cSRuntimeInputs_make(
        qcm_Hair2e3cScalarInput_make(runtime_ready,params.camera5_x),
        qcm_Hair2e3cScalarInput_make(runtime_ready,params.irradz.x),
        qcm_Hair2e3cWordInput_make(runtime_ready,params.scene24_flags),
        qcm_Hair2e3cWordInput_make(runtime_ready,params.sky_t22_word),
        qcm_Hair2e3cWordInput_make(sky_ready,params.sky_t23_converted_word),
        qcm_Hair2e3cQualification_make(sky_ready,sky_ready),
        qcm_Hair2e3cQualification_make(runtime_ready,runtime_ready)));
    qcm_Hair2e3cSLightingQualification lq = qcm_hair_2e3c_s_lighting_qualification(base,sq,runtime,semantic);
    bool s_sample = identity && hair_full_source_ready() && params.full_sampler_ready == 1u;
    qcm_Hair2e3cSLocal local = qcm_hair_2e3c_s_local(sq,qcm_Hair2e3cSLocalInputs_make(
        qcm_Hair2e3cVec4Input_make(s_sample,side_value),qcm_Hair2e3cQualification_make(s_sample,s_sample),
        qcm_Hair2e3cVec4Input_make(s_sample,control_value),qcm_Hair2e3cQualification_make(s_sample,s_sample)));
    qcm_Hair2e3cSAxes axes = qcm_hair_2e3c_s_axes(sq,basis,surface,local);
    qcm_Hair2e3cVec3 mfp = qcm_hair_2e3c_s_mfp(sq,surface,local,
        qcm_Hair2e3cQualification_make(authored,params.cached_word_ready == 1.0));
    qcm_Hair2e3cLocalInputs own_local = qcm_Hair2e3cLocalInputs_make(qcm_Hair2e3cVec4Input_make(native_sample,c),qcm_Hair2e3cVec4Input_make(native_sample,n),
        qcm_Hair2e3cQualification_make(native_sample,native_sample),qcm_Hair2e3cQualification_make(native_sample,native_sample),
        qcm_Hair2e3cVec3Input_make(params.instance_tint_ready == 1.0,params.instance_tint));
    qcm_Hair2e3cSMaterial material = qcm_hair_2e3c_s_material(lq,sq,base,qcm_Hair2e3cWordsInput_make(identity,params.r87),own_local);
    bool front_ready = params.front_ready == 1.0;
    qcm_Hair2e3cFrontInputs front_input = qcm_Hair2e3cFrontInputs_make(
        qcm_Hair2e3cVec3Input_make(front_ready,params.selfvis0),qcm_Hair2e3cScalarInput_make(front_ready,params.selfvis1),
        qcm_Hair2e3cVec3Input_make(front_ready,params.irradz),qcm_Hair2e3cVec3Input_make(front_ready,params.highlight_dir_vis),
        qcm_Hair2e3cScalarInput_make(front_ready,params.scene42_y),qcm_Hair2e3cScalarInput_make(front_ready,params.scene30_x),
        qcm_Hair2e3cScalarInput_make(front_ready,params.scene30_y),qcm_Hair2e3cIntInput_make(front_ready,params.scene30_w),
        qcm_Hair2e3cIntInput_make(front_ready,params.scene724_x),qcm_Hair2e3cQualification_make(front_ready,front_ready));
    qcm_Hair2e3cVec3 back_direction = qcm_hair_2e3c_s_back_direction(surface,axes,
        qcm_Hair2e3cVec3Input_make(params.view_position_ready == 1.0,view.away),
        qcm_Hair2e3cQualification_make(params.view_position_ready == 1.0,params.view_position_ready == 1.0));
    qcm_Hair2e3cSIrradiancePair pair = qcm_hair_2e3c_s_irradiance_pair(sq,surface,basis,front_input,back_direction,shared_front);
    bool probe_ready = authored && params.probe_ready == 1.0;
    qcm_Hair2e3cScalar probe_s = qcm_hair_2e3c_s_probe_gain(basis,position_input,qcm_Hair2e3cSProbeInputs_make(
        qcm_Hair2e3cScalarInput_make(probe_ready,params.entity8),
        qcm_Hair2e3cVec4Input_make(probe_ready,params.probe_position_radius),probe_ready,params.probe_packed_position,
        qcm_Hair2e3cVec3Input_make(probe_ready,params.scene196_xyz),qcm_Hair2e3cVec4Input_make(probe_ready,params.scene8),
        qcm_Hair2e3cQualification_make(probe_ready,probe_ready)));
    bool frame_ready = authored && params.s_frame_endpoints_ready == 1u &&
        (params.s_frame_derivative_source == 1u ||
         (params.s_frame_derivative_source == 2u && params.s_authored_quad_ready == 1u));
    precise float selected_coarse_dx_nv = select(params.s_frame_derivative_source == 1u, current_coarse_dx_nv, params.s_coarse_dx_nv);
    precise float selected_coarse_dy_nv = select(params.s_frame_derivative_source == 1u, current_coarse_dy_nv, params.s_coarse_dy_nv);
    qcm_HairSFrameProducerResult frame_producer = qcm_hair_s_frame_source_producer(qcm_HairSFrameProducerInputs_make(
        qcm_HairSFrameQualification_make(identity,identity),qcm_HairSFrameWordInput_make(identity,params.c8.z),
        qcm_HairSFrameFloatInput_make(frame_ready,view.nv),
        qcm_HairSFrameFloatInput_make(frame_ready,selected_coarse_dx_nv),qcm_HairSFrameFloatInput_make(frame_ready,selected_coarse_dy_nv),
        qcm_HairSFrameQualification_make(frame_ready,frame_ready),qcm_HairSFrameFloatInput_make(frame_ready,params.entity12),
        qcm_HairSFrameFloatInput_make(frame_ready,params.scene7_y),qcm_HairSFrameFloatInput_make(frame_ready,params.scene7_z),
        qcm_HairSFrameQualification_make(frame_ready,frame_ready)));
    qcm_Hair2e3cScalar frame_response = qcm_hair_2e3c_s_frame_response(lq,view,qcm_Hair2e3cSFrameResponseInput_make(
        frame_ready,qcm_Hair2e3cWordInput_make(frame_ready,params.cached_numeric_profile),
        qcm_Hair2e3cScalarInput_make(frame_ready,params.scene7_y),qcm_Hair2e3cScalarInput_make(frame_ready,params.scene7_z),
        qcm_Hair2e3cScalarInput_make(frame_ready,params.entity12),
        qcm_Hair2e3cScalarInput_make(frame_ready,selected_coarse_dx_nv),qcm_Hair2e3cScalarInput_make(frame_ready,selected_coarse_dy_nv),
        qcm_Hair2e3cScalarInput_make(frame_ready,view.nv),
        qcm_Hair2e3cQualification_make(frame_ready,frame_ready),qcm_Hair2e3cQualification_make(frame_ready,frame_ready),
        qcm_Hair2e3cQualification_make(frame_ready,frame_ready)),frame_producer);
    bool reflection_ready = authored && params.s_reflection_ready == 1u;
    qcm_Hair2e3cSAmbient ambient_s = qcm_hair_2e3c_s_ambient(lq,sq,surface,view,material,pair,probe_s,frame_response,
        qcm_Hair2e3cSAmbientInputs_make(qcm_Hair2e3cVec4Input_make(authored,params.entity32_rgba),
        qcm_Hair2e3cScalarInput_make(params.ambient_ready == 1.0,params.scene7_x),
        qcm_Hair2e3cVec3Input_make(reflection_ready,params.s_reflected_rgb),
        qcm_Hair2e3cQualification_make(reflection_ready,reflection_ready),
        qcm_Hair2e3cVec4Input_make(ambient_sample,ambient_lut),qcm_Hair2e3cQualification_make(ambient_sample,ambient_sample)));
    bool lobe_ready = authored && params.s_main_lobes_ready == 1u;
    qcm_Hair2e3cContribution main_s = qcm_hair_2e3c_s_main(base,lq,sq,surface,view,filtered_surface,axes,material,ambient_s,
        hair_2e3c_main_inputs(main_sample,main_lut),qcm_Hair2e3cSMainInputs_make(
        qcm_Hair2e3cScalarInput_make(lobe_ready,params.scene84_z),qcm_Hair2e3cScalarInput_make(lobe_ready,params.scene84_w),
        qcm_Hair2e3cQualification_make(lobe_ready,lobe_ready),
        qcm_HairSCachedQualification_make(lobe_ready,lobe_ready && params.cached_word_ready == 1.0),
        qcm_HairSCachedWordInput_make(lobe_ready,params.s_cached_lobe_profile)),shared_main,shared_main_coat);
    qcm_Hair2e3cVec3 incoming_s = qcm_hair_2e3c_s_incoming(ambient_s,main_s);
    bool aux_ready = authored && params.s_aux_inputs_ready == 1u && s.sample_index_available;
    // scene273.x comes from the strict readonly OWNER bindgroup3/b1 schema.
    // There is deliberately no independent hair params.scene273_x default.
    qcm_Hair2e3cSAux aux = qcm_hair_2e3c_s_aux(lq,surface,mfp,qcm_Hair2e3cSAuxInputs_make(
        qcm_Hair2e3cScalarInput_make(aux_ready,s.fragment_position.w),
        qcm_Hair2e3cScalarInput_make(aux_ready,params.camera8_z),qcm_Hair2e3cScalarInput_make(aux_ready,params.scene133_z),
        qcm_Hair2e3cVec2Input_make(aux_ready,float2(preparation_params.scene273_x, params.scene273_y)),
        qcm_Hair2e3cQualification_make(aux_ready,aux_ready)));
    qcm_Hair2e3cSTerminal result = qcm_hair_2e3c_s_terminal(lq,sq,surface,incoming_s,incoming_d,
        qcm_Hair2e3cScalarInput_make(params.entity_scale_ready == 1.0,params.entity_scale),aux,semantic);
    uint issues = result.issues | axes.issues | pair.issues;
    if (issues != 0u) { return hair_2e3c_full_failure(issues); }
    // Both routes consume completed own S/D/aux/terminal results above.
    // Failed/uncomputed payloads have already returned through their issues.
    bool hair_enabled_transport = aux.enabled && result.aux_enabled;
    bool hair_disabled_transport = !aux.enabled && !result.aux_enabled
        && qcm_hair_2e3c_finite3(aux.scaled_mfp)
        && !any(aux.scaled_mfp < ((float3)(0.0)))
        && all(aux.scaled_mfp == ((float3)(0.0)));
    if (!authored || params.full_route_ready != 1u || !hair_full_source_ready()
        || any(asuint(params.full_camera9_xy) != uint2(0x3f800000u, 0u))
        || surface.mark != 0.0 || !(hair_enabled_transport || hair_disabled_transport)) {
        return hair_2e3c_full_failure(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_unsupported);
    }
    // Keep the signed terminal formulas intact. This authored RG11B10 transport
    // only qualifies finite nonnegative radiance; unsupported signs stay visible.
    if (any(result.target0.xyz < ((float3)(0.0))) || any(result.target1.xyz < ((float3)(0.0)))
        || !qcm_hair_2e3c_finite4(result.target0) || !qcm_hair_2e3c_finite4(result.target1)
        || !qcm_hair_2e3c_finite3(aux.sqrt_cd) || !qcm_hair_2e3c_finite3(aux.half_mfp)) {
        return hair_2e3c_full_failure(qcm_hair_2e3c_issue_range|qcm_hair_2e3c_issue_nonfinite);
    }
    if (hair_disabled_transport) {
        // Original disabled u7 phi is zero. loc2 is explicit typed INACTIVE
        // preview transport, not original u6 production or restored no-write.
        // Disabled core/neighbor-D never use its color/halfR; typed checks remain.
        return Hair2e3cFullResult_make(0u,result.target0,result.target1,
            ((float4)(0.0)),((float2)(0.0)));
    }
    // UNORM color targets perform their normal typed conversion. No extra clamp.
    return Hair2e3cFullResult_make(0u,result.target0,result.target1,
        float4(aux.sqrt_cd, aux.half_mfp.x),aux.half_mfp.yz);
}