// Unit first-layer local fields with file-owned side colour/shape/amount.
// The generated scene VS owns skinning and the preview frame. Studio lighting
// is authored; native angular-diffuse and full scene/MRT parity are not claimed.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (!engine_source_record_validated() || params.source_layer_enabled != 1u) { return a; }

    float4 colour = sample_color(s.uv);
    float4 normal_sample = sample_normal(s.uv);
    qcm_CharacterLocal local = qcm_character_basic_local(colour, normal_sample,
        params.tint_word, params.s_coefficient_word, params.g_normal_word,
        params.luminance_word, float4(1.0, 0.0, 0.0, 1.0), 1.0);
    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,
        s.world_tangent.xyz, s.world_tangent.w, s.front_facing,
        params.prefix_y, local.normal_xy);

    float4 side_sample = sample_side_response(s.uv);
    // The admitted domain clears film, retro, Ready and execution presence.
    // Side colour comes from the prepared material RGB, not the side image RGB.
    SurfaceLitSide side = qcm_map_layer_side_local(local.layer_rgb,
        params.side_words,
        uint4(params.s_coefficient_word, params.g_normal_word, params.luminance_word, 0u),
        uint4(params.side_mix_word, 0u, 0u, 0u),
        uint4(0u, 0u, 0u, params.side_shape_word),
        uint4(0u, params.side_base_word, 0u, 0u), side_sample, 1u);
    // Native side-group activation also enables the angular diffuse response.
    // Zero amount/presence/retro does not disable that response.
    side.angular_diffuse_enabled = (params.side_words.x & 0x0007c000u) != 0u;

    bool valid = engine_color_is_resident() && engine_normal_is_resident()
        && engine_side_response_is_resident() && qcm_character_finite2(s.uv)
        && qcm_character_finite(side_sample.r)
        && local.computed == 1u && local.issues == 0u
        && normal.computed == 1u && normal.issues == 0u
        && qcm_character_finite3(side.rgb) && qcm_character_finite(side.shape)
        && qcm_character_finite(side.amount);
    if (valid) {
        a.albedo = local.layer_rgb;
        a.reflectance = local.alpha_scalar2149;
        // Preserve native local G; the selected lighting model owns its later conversion.
        a.smoothness = local.smoothness_g;
        a.normal = normal.value;
        a.occlusion = local.visibility_b;
        a.side = side;
    }
    // These are the ordinary opaque preview outputs, not the native loop's
    // separate coverage accumulator. No first-layer gate multiplies the fields.
    a.opacity = 1.0;
    a.coverage = 1.0;
    a.material_valid = valid;
    if (params.source_rgb_reflectance != 0u) {
        surface_lit_rgb_reflectance(a);
    }
    return a;
}
