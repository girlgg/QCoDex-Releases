// Exact SP2335 unit source-local MFP and independently inactive scope view.
// These are workbench view semantics, not native cb3[26] values or a mask fallback.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (!engine_source_record_validated() || params.source_layer_enabled != 1u
        || params.preview_retro_selection != 1u || params.preview_retro_colour_raise != 0u
        || params.retro_controls != 0x0e0741c0u || params.retro_execution != 0x20001000u
        || params.prefix_x != 0x80060082u || params.preview_mfp_phase_policy != 1u) return a;
    precise float4 colour = sample_color(s.uv);
    precise float4 normal_sample = sample_normal(s.uv);
    precise float4 side_sample = sample_retro_side(s.uv);
    // Source readiness is required even though the explicitly disabled colour
    // projection does not alter C in this workbench view.
    precise float projection = sample_retro_projection(s.uv).r;
    precise float tint_mask = 1.0;
    if (params.source_tint_mask_enabled != 0u) tint_mask = sample_tint_mask(s.uv).r;
    qcm_CharacterLocal local = qcm_character_basic_local(colour,normal_sample,params.tint_word,
        params.s_coefficient_word,params.g_normal_word,params.luminance_word,float4(1,0,0,1),tint_mask);
    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
        s.world_tangent.w,s.front_facing,params.prefix_y,local.normal_xy);
    precise float blue = (params.retro_controls & (1u<<24u)) != 0u ? 1.0 : side_sample.b;
    precise float gain = blue * qcm_character_local_packed3(params.retro_coefficient_word).z;
    precise float retro_a = (params.retro_execution & (1u<<29u)) != 0u ? 0.0 : gain;
    precise float retro_b = gain;
    // Unit first-layer recurrence yields these two independent lanes. Inactive
    // chooses A.xxx, whereas the unimplemented unmasked branch would choose
    // (B,luma(A.xxx),0). Do not erase B or reinterpret it as a scalar side gain.
    precise float3 coefficients = retro_a.xxx;
    a.material_valid = engine_color_is_resident() && engine_normal_is_resident()
        && engine_retro_side_is_resident() && engine_retro_projection_is_resident()
        && (params.source_tint_mask_enabled == 0u || engine_tint_mask_is_resident())
        && qcm_character_finite2(s.uv) && qcm_character_finite4(side_sample)
        && qcm_character_finite(projection) && qcm_character_finite(retro_b)
        && qcm_character_finite3(coefficients) && local.computed == 1u && local.issues == 0u
        && normal.computed == 1u && normal.issues == 0u;
    if (a.material_valid) {
        a.albedo = local.layer_rgb;
        a.reflectance = local.alpha_scalar2149;
        a.smoothness = local.smoothness_g;
        a.normal = normal.value;
        a.occlusion = local.visibility_b;
        a.retro_rgb = float4(coefficients,1.0);
    }
    // The native side diffuse fit exists independently of its zero grazing
    // amount. Raster SH remains a workbench environment service.
    a.side.angular_diffuse_enabled = true;
    a.side.presence = (params.retro_execution & (1u<<16u)) != 0u ? 1.0 : 0.0;
    if (params.source_geometric_normal_filter != 0u) {
        float scale = params.preview_normal_derivative_scale;
        float3 geometric = s.raw_world_normal * (s.front_facing ? 1.0 : -1.0);
        float length_squared = dot(geometric,geometric);
        a.material_valid = a.material_valid && qcm_character_finite(scale) && scale >= 0.0
            && qcm_character_finite(length_squared) && length_squared > 0.0;
        a.geometric_roughness_filter = float4(geometric*rsqrt(length_squared),scale);
    }
    if (params.source_rgb_reflectance != 0u) surface_lit_rgb_reflectance(a);
    surface_lit_native_local_inputs(a,params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    if (a.material_valid) {
        uint4 mfp_words = uint4(params.retro_controls,params.retro_execution,0u,0u);
        uint4 mfp_r86 = uint4(params.s_coefficient_word,params.g_normal_word,
            params.luminance_word,params.retro_coefficient_word);
        float3 folded_mfp = qcm_map_local_mfp(mfp_words,mfp_r86,side_sample);
        // Actual SP prefix17 is enabled. Use the original bit-affine peak
        // remap, including its zero-colour path, before any frame projection.
        float3 mfp = qcm_map_post_aggregate_mfp(surface_lit_diffuse(a),
            uint4(params.prefix_x,params.prefix_y,0u,0u),folded_mfp);
        a.screen_mean_free_path = mfp;
        // Unit first ordinal0 update is guaranteed by the source record guard.
        // It is the original2248 event, independent of EXEC16 side presence.
        a.screen_mfp_presence = 1.0;
        // The exact qualified EXEC20-clear path carries the original zero seed.
        a.screen_aggregate_wet = 0.0;
        a.material_valid = a.material_valid && qcm_character_finite3(mfp);
    }
    return a;
}

[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s = engine_surface_at_sample(input,front_facing,sample_index);
    return qcm_mfp_surface_mrt(s,evaluate_material(s));
}
