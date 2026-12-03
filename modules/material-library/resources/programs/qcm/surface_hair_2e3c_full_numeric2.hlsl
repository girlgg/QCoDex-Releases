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
qcm_Hair2e3cMaterialQualification hair_2e3c_material_qualification_numeric2(qcm_Hair2e3cProfileInputs p);
qcm_Hair2e3cScalar hair_2e3c_s_power07489_numeric2(float r4, uint numeric_profile, qcm_Hair2e3cSMainInputs p);
qcm_Hair2e3cScalar hair_2e3c_s_lobe_numeric2(float smoothness, float3 axis, float anisotropy, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cView view, float scene84_z, bool first, uint numeric_profile, qcm_Hair2e3cSMainInputs p);
qcm_Hair2e3cSLobes hair_2e3c_s_main_lobes_numeric2(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cMainGeometry main, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p);
qcm_Hair2e3cContribution hair_2e3c_s_main_numeric2(qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSMaterial material, qcm_Hair2e3cSAmbient ambient, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p, qcm_Hair2e3cMainGeometry shared_main, qcm_Hair2e3cSharedMainCoat shared_main_coat);
qcm_HairSFrameFactorResult hair_s_frame_factor_from_source_producer_numeric2(qcm_HairSFrameProducerResult p, qcm_HairSFrameWordInput conversion_profile);
qcm_Hair2e3cScalar hair_2e3c_s_frame_response_numeric2(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cView view, qcm_Hair2e3cSFrameResponseInput p, qcm_HairSFrameProducerResult producer);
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
    a.albedo = ((float3)(0.0));
    a.emissive = float3(8.0, 0.0, 8.0);
    a.opacity = 1.0;
    return a;
}

// Own 2e3c pure Target1 caller. Original VS runtime data is supplied at its
// named semantic endpoints; geometry/derivatives/depth are labelled preview.
qcm_Hair2e3cMaterialQualification hair_2e3c_qualification(Surface s, qcm_mask_Result mask) {
    bool authored = params.preview_diffuse_ready == 1.0 || params.preview_full_material_ready == 1u;
    bool identity = hair_local_source_ready();
    bool owner = params.preview_owner_domain_ready == 1.0 && params.mask_preview_ready == 1.0
        && mask.valid && mask.issues == 0u && s.sample_index_available;
    return hair_2e3c_material_qualification_numeric2(qcm_Hair2e3cProfileInputs_make(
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
    full_side_value = side_texture.Sample(side_sampler, engine_physical_uv(uv.value,engine_side_metrics()));
    if ((params.r85.y & 0x00100000u) != 0u) {
        full_control_value = control_texture.Sample(control_sampler, engine_physical_uv(uv.value,engine_control_metrics()));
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
    qcm_Hair2e3cScalar frame_response = hair_2e3c_s_frame_response_numeric2(lq,view,qcm_Hair2e3cSFrameResponseInput_make(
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
    qcm_Hair2e3cContribution main_s = hair_2e3c_s_main_numeric2(base,lq,sq,surface,view,filtered_surface,axes,material,ambient_s,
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

// Exact selected numeric profile 2 source projection.
// Same canonical ABI; failure profile0 and actual raw selector reads are retained.
// Fixed5 is unchanged and belongs to the separate Root implementation.
qcm_Hair2e3cMaterialQualification hair_2e3c_material_qualification_numeric2(qcm_Hair2e3cProfileInputs p) {
    qcm_Hair2e3cMaterialQualification q = qcm_hair_2e3c_material_qualification(p);
    if (q.issues!=0u) { return q; }
    if (q.numeric_profile!=2u) {
        return qcm_Hair2e3cMaterialQualification_make(qcm_hair_2e3c_issue_profile,((uint4)(0u)),((uint4)(0u)),((uint4)(0u)),0.0,0u);
    }
    return q;
}

qcm_Hair2e3cScalar hair_2e3c_s_power07489_numeric2(float r4, uint numeric_profile, qcm_Hair2e3cSMainInputs p) {
    uint qualified = qcm_hair_2e3c_qualification_issues(p.own_lobe_producer);
    if (qualified!=0u) { return qcm_Hair2e3cScalar_make(qualified,0.0); }
    if (!qcm_hair_2e3c_finite(r4) || r4<=0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    if (numeric_profile!=2u) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_profile,0.0); }
    qcm_HairSCachedMainLobeInputs input = qcm_HairSCachedMainLobeInputs_make(p.own_cached_identity,p.own_cached_profile,
        qcm_HairSCachedWordInput_make(true,asuint(r4)),
        qcm_HairSCachedQualification_make(p.own_lobe_producer.provided,p.own_lobe_producer.qualified));
    qcm_HairSCachedWordResult result = qcm_hair_s_cached_main_lobe_word(input);
    // Cached leaf has a different issue namespace. Do not OR it into D codes.
    if (result.issues!=0u || !result.computed) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float value = asfloat(result.value_word);
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

qcm_Hair2e3cScalar hair_2e3c_s_lobe_numeric2(float smoothness, float3 axis, float anisotropy, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cView view, float scene84_z, bool first, uint numeric_profile, qcm_Hair2e3cSMainInputs p) {
    uint issues = geometry.issues|view.issues;
    if (issues!=0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    precise float rough0 = 1.0-smoothness; precise float rough = max(rough0,asfloat(0x3cf5c28fu));
    precise float rough2 = rough*rough; precise float r4 = rough2*rough2;
    precise float aniso0 = 1.0-anisotropy; precise float a = max(aniso0,asfloat(0x3c23d70au)); precise float a2 = a*a;
    precise float cosine_axis = dot(axis,geometry.half_s); precise float cosine_axis2 = cosine_axis*cosine_axis;
    precise float a2_r4 = a2*r4; if (!first) { a2_r4=r4*a2; }
    precise float a2_r4_r4 = a2_r4*r4;
    precise float plane0 = 1.0-geometry.cos_n_squared; precise float plane = plane0-cosine_axis2;
    precise float axis_term = r4*cosine_axis2; precise float plane_term = a2_r4*plane;
    precise float distribution0 = plane_term+axis_term; precise float normal_term = a2_r4_r4*geometry.cos_n_squared;
    precise float distribution = distribution0+normal_term;
    precise float one_minus = 1.0-r4; precise float nv2 = view.nv*view.nv; precise float abs_nl2 = geometry.abs_nl*geometry.abs_nl;
    precise float view_mul = one_minus*nv2; precise float view_arg = view_mul+r4;
    precise float light_mul = one_minus*abs_nl2; precise float light_arg = light_mul+r4;
    if (!qcm_hair_2e3c_finite(r4) || !qcm_hair_2e3c_finite(a2) || !qcm_hair_2e3c_finite(distribution) || !qcm_hair_2e3c_finite(view_arg) || !qcm_hair_2e3c_finite(light_arg) || view_arg<=0.0 || light_arg<=0.0) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0);
    }
    // Source add nsw cannot overflow on finite positive float words after arithmetic shift.
    int view_word = (asint(view_arg)>>1u)+532487669;
    int light_word = (asint(light_arg)>>1u)+532487669;
    precise float view_approx = asfloat(view_word); precise float light_approx = asfloat(light_word);
    precise float view_weight = view_approx*geometry.abs_nl; precise float light_weight = light_approx*view.nv;
    precise float sum = view_weight+light_weight; precise float distribution2 = distribution*distribution;
    precise float twice = distribution2*2.0; precise float denominator0 = twice*sum;
    if (!qcm_hair_2e3c_finite(denominator0)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float denominator = max(denominator0,asfloat(0x00800000u)); precise float inv_denominator = 1.0/denominator;
    qcm_Hair2e3cScalar powered = hair_2e3c_s_power07489_numeric2(r4,numeric_profile,p);
    if (powered.issues!=0u) { return powered; }
    precise float shift = scene84_z*asfloat(0x3ec074ebu); precise float shifted = powered.value+shift;
    if (!qcm_hair_2e3c_finite(shifted)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    int shifted_word = asint(shifted);
    if (shifted_word< -17624637) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_integer_domain,0.0); }
    precise float reciprocal = asfloat(2129859010u-asuint(shifted));
    precise float leading = a*r4; if (!first) { leading=r4*a; }
    precise float response0 = leading*inv_denominator; precise float response1 = response0*a2_r4_r4;
    precise float response2 = response1*powered.value; precise float value = response2*reciprocal;
    if (!qcm_hair_2e3c_finite(response0) || !qcm_hair_2e3c_finite(response1) || !qcm_hair_2e3c_finite(response2) || !qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

qcm_Hair2e3cSLobes hair_2e3c_s_main_lobes_numeric2(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cMainGeometry main, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p) {
    uint issues = qcm_hair_2e3c_s_neutral_issues(q,surface)|material_q.issues|view.issues|axes.issues|geometry.issues|main.issues|qcm_hair_2e3c_scalar_issues(p.scene84_z);
    if (issues!=0u) { return qcm_Hair2e3cSLobes_make(issues,0.0,0.0,((float3)(0.0))); }
    precise float multiplier = 1.0;
    if (!input.smoothness_mode.provided) { return qcm_Hair2e3cSLobes_make(qcm_hair_2e3c_issue_missing,0.0,0.0,((float3)(0.0))); }
    if (input.smoothness_mode.value!=2) {
        uint multiplier_issues = qcm_hair_2e3c_scalar_issues(input.smoothness_multiplier);
        if (multiplier_issues!=0u) { return qcm_Hair2e3cSLobes_make(multiplier_issues,0.0,0.0,((float3)(0.0))); }
        multiplier=input.smoothness_multiplier.value;
    }
    precise float once_sat = qcm_hair_2e3c_sat(surface.local_g); precise float twice_sat = qcm_hair_2e3c_sat(once_sat);
    precise float second_g = multiplier*twice_sat;
    qcm_Hair2e3cScalar first_lobe = hair_2e3c_s_lobe_numeric2(main.smoothness,axes.axis_a,axes.anisotropy,geometry,view,p.scene84_z.value,true,q.numeric_profile,p);
    qcm_Hair2e3cScalar second_lobe = hair_2e3c_s_lobe_numeric2(second_g,axes.axis_b,axes.anisotropy,geometry,view,p.scene84_z.value,false,q.numeric_profile,p);
    qcm_Hair2e3cVec3 prefix = qcm_hair_2e3c_s_prefix72(material_q,surface);
    uint kernel = first_lobe.issues|second_lobe.issues|prefix.issues;
    if (kernel!=0u) { return qcm_Hair2e3cSLobes_make(kernel,0.0,0.0,((float3)(0.0))); }
    precise float3 weighted = prefix.value*first_lobe.value;
    precise float3 response = ((float3)(second_lobe.value))+weighted; // %9959 + weighted A, original B-first add
    if (!qcm_hair_2e3c_finite3(response)) { return qcm_Hair2e3cSLobes_make(qcm_hair_2e3c_issue_numeric_domain,0.0,0.0,((float3)(0.0))); }
    return qcm_Hair2e3cSLobes_make(0u,first_lobe.value,second_lobe.value,response);
}

qcm_Hair2e3cContribution hair_2e3c_s_main_numeric2(qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSMaterial material, qcm_Hair2e3cSAmbient ambient, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p, qcm_Hair2e3cMainGeometry shared_main, qcm_Hair2e3cSharedMainCoat shared_main_coat) {
    uint prerequisite = qcm_hair_2e3c_s_neutral_issues(q,surface)|base.issues|material_q.issues|ambient.issues|material.issues;
    if (prerequisite!=0u) { return qcm_hair_2e3c_contribution_failure(prerequisite); }
    qcm_Hair2e3cMainGeometry main = shared_main;
    if (main.issues!=0u) { return qcm_hair_2e3c_contribution_failure(main.issues); }
    if (!main.enabled) { return qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))); }
    uint active_issues = axes.issues|qcm_hair_2e3c_scalar_issues(p.scene84_w);
    if (active_issues!=0u) { return qcm_hair_2e3c_contribution_failure(active_issues); }
    qcm_Hair2e3cSLobeGeometry geometry = qcm_hair_2e3c_s_lobe_geometry(surface,view,main,input.direction.value,input.control_w.value,p.scene84_w.value);
    qcm_Hair2e3cSLobes lobes = hair_2e3c_s_main_lobes_numeric2(q,material_q,surface,view,axes,geometry,main,input,p);
    qcm_Hair2e3cScalar fraction = qcm_hair_2e3c_cached5(1.0-abs(main.lh),q.numeric_profile);
    if (!shared_main_coat.executed) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_qualification); }
    qcm_Hair2e3cScalar coat = shared_main_coat.result;
    uint kernel = lobes.issues|fraction.issues|coat.issues;
    if (kernel!=0u) { return qcm_hair_2e3c_contribution_failure(kernel); }
    precise float3 inverse_f0 = ((float3)(1.0))-surface.f0;
    precise float3 fresnel_mul = inverse_f0*fraction.value; precise float3 fresnel = fresnel_mul+surface.f0;
    precise float one_minus_coat = 1.0-coat.value;
    precise float3 coat_color = coat.value*material.coat_color;
    precise float3 response0 = fresnel*lobes.response; precise float3 response = response0*one_minus_coat;
    precise float3 phi_f0 = ambient.phi*surface.f0; precise float3 compensation = phi_f0*response;
    precise float3 with_coat = response+coat_color; precise float3 with_compensation = with_coat+compensation;
    precise float3 light_visibility = main.light*main.visibility;
    precise float3 incident = main.nl_soft*light_visibility; precise float3 product = incident*with_compensation;
    if (!qcm_hair_2e3c_finite3(fresnel) || !qcm_hair_2e3c_finite3(response) || !qcm_hair_2e3c_finite3(compensation) || !qcm_hair_2e3c_finite3(product)) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float3 capped = min(product,((float3)(32255.0))); precise float3 value = capped*surface.coverage;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain); }
    return qcm_Hair2e3cContribution_make(0u,true,value);
}

qcm_HairSFrameFactorResult hair_s_frame_factor_from_source_producer_numeric2(qcm_HairSFrameProducerResult p, qcm_HairSFrameWordInput conversion_profile) {
    if ((p.issues != 0u)) {
        return qcm_hair_s_frame_empty_factor(p.issues, 0u, p.branch_enabled, conversion_profile.value);
    }
    if ((!p.branch_enabled)) {
        return qcm_hair_s_frame_empty_factor(0u, 0u, false, conversion_profile.value);
    }
    uint issues = 0u;
    if ((!p.computed)) { issues = issues | qcm_hair_s_frame_issue_dependency; }
    if ((p.prefix_profile != qcm_hair_s_frame_prefix_source_ordered)) {
        issues = issues | qcm_hair_s_frame_issue_profile;
    }
    if ((!conversion_profile.provided)) { issues = issues | qcm_hair_s_frame_issue_missing; }
    if ((conversion_profile.value != qcm_hair_s_frame_conversion_own_cached_composition)) {
        issues = issues | qcm_hair_s_frame_issue_profile;
    }
    if ((issues != 0u)) {
        return qcm_hair_s_frame_empty_factor(issues, 0u, true, conversion_profile.value);
    }
    // Explicit preview composition: source-produced h / one-minus-Nv words
    // followed by own cached fused C/B + affine/F2I/FTZ-SAT integer leaves.
    // C/B relation is COMPUTED, never supplied via a ready/range-only promise.
    qcm_HairSFrameCoeffWords coefficients = qcm_hair_s_frame_coeff_generate_words(qcm_HairSFrameCoeffInputs_make(
        qcm_HairSFrameCoeffQualification_make(true, true),
        qcm_HairSFrameCoeffWordInput_make(true, qcm_hair_s_frame_coeff_profile_own_sm120_static),
        qcm_HairSFrameCoeffWordInput_make(true, p.source.h_frame_word),
        qcm_HairSFrameCoeffQualification_make(true, true)));
    if (((coefficients.issues != 0u) || !coefficients.computed)) {
        return qcm_hair_s_frame_empty_factor(qcm_hair_s_frame_issue_dependency,
            coefficients.issues, true, conversion_profile.value);
    }
    uint affine_word = qcm_hair_s_cached_bounded_affine_rn_word(
        p.source.one_minus_nv_word, coefficients.coefficient_word, coefficients.bias_word);
    uint converted_word = qcm_cached_f2i_rzi_ftz_word(affine_word);
    return qcm_HairSFrameFactorResult_make(0u, 0u, true, true,
        p.prefix_profile, conversion_profile.value,
        coefficients.coefficient_word, coefficients.bias_word,
        affine_word, converted_word, qcm_cached_add_zero_ftz_sat_word(converted_word));
}

qcm_Hair2e3cScalar hair_2e3c_s_frame_response_numeric2(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cView view, qcm_Hair2e3cSFrameResponseInput p, qcm_HairSFrameProducerResult producer) {
    uint issues = q.issues|view.issues|qcm_hair_2e3c_scalar_issues(p.scene7_y)|qcm_hair_2e3c_scalar_issues(p.scene7_z)|qcm_hair_2e3c_scalar_issues(p.entity12)|qcm_hair_2e3c_scalar_issues(p.coarse_dx_nv)|qcm_hair_2e3c_scalar_issues(p.coarse_dy_nv)|qcm_hair_2e3c_scalar_issues(p.sat_nv)|qcm_hair_2e3c_qualification_issues(p.same_original_tuple)|qcm_hair_2e3c_qualification_issues(p.original_sample_quad)|qcm_hair_2e3c_qualification_issues(p.selected_numeric_producer);
    if (issues!=0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    if (!p.provided || !p.numeric_profile.provided) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_missing,0.0); }
    if (producer.issues!=0u || !producer.branch_enabled || !producer.computed) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_numeric_domain,0.0); }
    if (p.numeric_profile.value!=q.numeric_profile || producer.prefix_profile!=qcm_hair_s_frame_prefix_source_ordered ||
        asuint(p.sat_nv.value)!=asuint(view.nv) || producer.source.sat_nv_word!=asuint(p.sat_nv.value) ||
        producer.source.coarse_dx_word!=asuint(p.coarse_dx_nv.value) || producer.source.coarse_dy_word!=asuint(p.coarse_dy_nv.value) ||
        producer.source.entity12_word!=asuint(p.entity12.value) || producer.source.scene7_y_word!=asuint(p.scene7_y.value) || producer.source.scene7_z_word!=asuint(p.scene7_z.value)) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_profile,0.0);
    }
    // Explicit bridge between local selector enums: p.numeric_profile is authored and
    // must equal this selected D preview mode. Neither enum is a renderer default.
    qcm_HairSFrameWordInput selector = qcm_HairSFrameWordInput_make(p.numeric_profile.provided,p.numeric_profile.value);
    qcm_HairSFrameFactorResult factor = hair_s_frame_factor_from_source_producer_numeric2(producer,selector);
    if (factor.issues!=0u || factor.dependency_issues!=0u || !factor.branch_enabled || !factor.computed || factor.prefix_profile!=qcm_hair_s_frame_prefix_source_ordered || factor.conversion_profile!=p.numeric_profile.value) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_numeric_domain,0.0);
    }
    precise float value = asfloat(factor.factor_word);
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_nonfinite,0.0); }
    if (value<0.0 || value>1.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_range,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}