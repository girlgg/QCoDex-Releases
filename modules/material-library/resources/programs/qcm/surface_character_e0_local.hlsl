// File validation comes from the provider; texture residency/mip mapping
// comes from the renderer. Neither is an authored qualification parameter.
uint3 character_file_gate(bool ready) {
    uint value = select(ready, 1u, 0u);
    return uint3(value, value, 2u);
}
// Opt-in selected own record UV/gate/weight and actual basic C/G branch.
// Semantic runtime snapshots are authored inputs, never raw file facts.
SurfaceLitAttributes e0_legacy_material(Surface s);
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.source_layer_profile==0u) { return e0_legacy_material(s); }
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    // Every branch before requests depends only on uniform material params.
    // No per-fragment failure/discard can replace UV with a zero packet.
    if (params.source_layer_profile!=1u
        || !all(character_file_gate(engine_source_record_validated())==uint3(1u, 1u, 2u))
        || !all(character_file_gate(engine_color_has_source_mip(0u) && engine_normal_has_source_mip(0u) && engine_weight_has_source_mip(0u) && engine_layer_mask_has_source_mip(0u))==uint3(1u, 1u, 2u))
        || !all(params.source_runtime_gate==uint3(1u, 1u, 1u))
        || !all(params.source_geometry_gate==uint3(1u, 1u, 1u))) { return a; }
    qcm_CharacterE0UvWords w = qcm_CharacterE0UvWords_make(params.layer_words_a.x,params.layer_words_a.y,
        params.layer_words_a.z,params.layer_words_a.w,params.s_coefficient_word,
        params.layer_words_b.z,params.layer_words_c.y,params.layer_words_c.z,
        params.layer_words_c.w,params.uv_parallax_word,params.uv_phase_word);
    // Current file words select the implemented output operations. These checks make
    // the selected unsupported branches explicit, never silently inactive.
    if ((w.flags256&8192u)==0u || (w.flags256&(512u|4194304u|16777216u|33554432u|67108864u))!=0u
        || (w.flags252&(2097152u|268435456u|2048u|4096u|536870912u|1073741824u))!=0u
        || (w.flags252&(128u|256u|1024u))!=(128u|256u|1024u)) { return a; }
    // F1406: weight R81 uses original TEXCOORDS0, before animated UV.
    precise float r81 = sample_weight(s.uv).r;
    qcm_CharacterE0WeightValues weight = qcm_character_e0_weight_values(w.flags252,s.color,r81);
    qcm_CharacterE0Prelude prelude = qcm_character_e0_prelude(params.prelude_emission_word,params.tint_word,w.static_offset264,
        params.source_raw77,params.source_scene30_x,
        params.source_instance_flags_index.x,params.source_instance_flags_index.y,
        params.source_overlay_control);
    // All prelude inputs are uniform. A failed static-offset carrier is not sampled.
    if (prelude.issues!=0u) { return a; }
    qcm_CharacterE0UvPlan plan = qcm_character_e0_layer_uv_plan(w,prelude.static_offset1186,character_file_gate(engine_source_record_validated()));
    // Plan failures are uniform raw/half-definition failures. No invalid
    // coordinate packet is sampled; varying UV issues are deliberately late.
    if (plan.computed!=1u || plan.issues!=0u) { return a; }
    qcm_CharacterE0UvRequest uv_request = qcm_character_e0_uv_request(plan,s.uv,params.source_scene504_w);
    // F2282: mandatory original bit10 R74 request precedes local colour/N.
    precise float r74 = sample_layer_mask(uv_request.request_uv).r;
    // F2288..91: comparison and both selects execute even with bit23 clear.
    bool threshold1736 = r74>asfloat(0x3f008081u);
    precise float binary1737 = select(threshold1736, 1.0, 0.0);
    precise float selected1738 = select((w.flags252&8388608u)!=0u, binary1737, r74);
    precise float weight1741 = selected1738*weight.weight1018;
    bool source1744 = weight1741>=asfloat(0x3b808081u);
    bool source938 = 0u==0u; // original slot0 comparison
    bool source1745 = source938 || source1744;
    // Uniform C/N static decodes precede both implicit local requests, as in
    // F2313..2389. Unimplemented side/Tx producers are an explicit later cut.
    qcm_CharacterE0Coefficients coefficients = qcm_character_e0_coefficients(params.layer_words_b.x,params.tint_word,
        params.layer_words_b.y,params.layer_words_b.z,params.layer_words_c.x,params.layer_words_c.y);
    if (coefficients.issues!=0u) { return a; }
    precise float4 color_sample = sample_color(uv_request.request_uv);
    qcm_CharacterE0Colour color = qcm_character_e0_colour(color_sample,prelude.static_tint1168,params.s_coefficient_word,
        coefficients,params.luminance_word);
    // Implicit normal request is unconditional with respect to varying
    // colour failures. It uses the same original requested coordinates.
    precise float4 normal_sample = sample_normal(uv_request.request_uv);
    qcm_CharacterE0Normal normal = qcm_character_e0_normal(normal_sample,params.g_normal_word,uv_request.normal_rotation);
    qcm_CharacterNormal normal_frame = qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_MISSING);
    if (normal.computed==1u && normal.issues==0u) {
        normal_frame=qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
            s.world_tangent.w,s.front_facing,params.prefix_y,normal.normal_xy2237);
    }
    // Source first-layer phi assigns actual C/N/G directly, regardless of
    // zero weight; %1381/%2834 coverage is independently literal previous0.
    // This preview does not reinterpret either weight or coverage as opacity.
    a.material_valid=weight.issues==0u && prelude.issues==0u && uv_request.issues==0u
        && qcm_character_finite(weight1741) && source1745
        && color.computed==1u && color.issues==0u && normal.computed==1u && normal.issues==0u
        && normal_frame.computed==1u && normal_frame.issues==0u;
    if (a.material_valid) {
        a.albedo=color.rgb2146;
        a.reflectance=color.alpha2149;
        a.smoothness=normal.smoothness2236;
        a.normal=normal_frame.value;
    }
    // Explicit unchanged opaque/lighting boundary; remaining side/Tx,
    // source lighting and MRT consumers are not claimed by this local route.
    a.occlusion=1.0;
    a.emissive=((float3)(0.0));
    a.opacity=1.0;
    a.coverage=1.0;
    a.transmittance=((float3)(0.0));
    return a;
}

// Own PS e0c71d07 local channels, before native instance/side/scene overlays.
// Editable UV and rotation are explicitly authored pre-overlay preview cuts;
// they are not the original animated/parallax/instance UV producer.
SurfaceLitAttributes e0_legacy_material(Surface s) {
    precise float2 uv_scaled = s.uv*params.authored_uv_scale_offset.xy;
    precise float2 uv = uv_scaled+params.authored_uv_scale_offset.zw;
    // Both original local channel requests precede every varying rejection.
    precise float4 color = sample_color(uv);
    precise float4 normal = sample_normal(uv);
    qcm_CharacterLocal local = qcm_character_e0_local(color,normal,params.tint_word,
        params.s_coefficient_word,params.g_normal_word,params.luminance_word,
        params.authored_normal_rotation);
    qcm_CharacterNormal normal_frame = qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_MISSING);
    if (local.computed==1u && local.issues==0u) {
        normal_frame = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
            s.world_tangent.w,s.front_facing,params.prefix_y,local.normal_xy);
    }
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = all(character_file_gate(engine_source_record_validated())==uint3(1u, 1u, 2u))
        && all(character_file_gate(engine_color_has_source_mip(0u) && engine_normal_has_source_mip(0u))==uint3(1u, 1u, 2u))
        && all(params.authored_cut_gate==uint3(1u, 1u, 1u))
        && qcm_character_finite2(uv_scaled) && qcm_character_finite2(uv)
        && local.computed==1u && local.issues==0u
        && normal_frame.computed==1u && normal_frame.issues==0u;
    // Failed fields stay unconsumed by the model's existing late validity gate.
    if (a.material_valid) {
        a.albedo = local.layer_rgb;
        a.reflectance = local.alpha_scalar2149;
        a.smoothness = local.smoothness_g;
        a.normal = normal_frame.value;
    }
    // Explicit opaque/preview lighting, not own native layered coverage,
    // visibility-B, transmission, scene overlays, lighting or dual MRT resolve.
    a.occlusion = 1.0;
    a.emissive = ((float3)(0.0));
    a.opacity = 1.0;
    a.coverage = 1.0;
    a.transmittance = ((float3)(0.0));
    return a;
}
