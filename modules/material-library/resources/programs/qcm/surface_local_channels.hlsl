// The provider qualifies the static primary-UV, basic colour and direct-G
// branch. Native execution bits are decoded there into source_layer_enabled.
// These are the existing local C/S/G/GA leaves with preview lighting/frame;
// runtime side overlays and complete native frame outputs are outside this cut.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (params.source_layer_enabled != 1u || !engine_source_record_validated()) { return a; }
    precise float4 c = sample_color(s.uv);
    precise float tint_mask = 1.0;
    if (params.source_tint_mask_enabled != 0u) { tint_mask = sample_tint_mask(s.uv).r; }
    precise float4 n = sample_normal(s.uv);
    qcm_CharacterLocal local = qcm_character_basic_local(c,n,params.tint_word,
        params.s_coefficient_word,params.g_normal_word,params.luminance_word,float4(1.0,0.0,0.0,1.0),tint_mask);
    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
        s.world_tangent.w,s.front_facing,params.prefix_y,local.normal_xy);
    precise float3 emission = float3(0.0,0.0,0.0);
    bool emission_valid = true;
    if (params.source_emission_enabled != 0u) {
        precise float3 sampled = sample_emission(s.uv).rgb;
        precise float3 colour = qcm_character_local_packed3(params.emission_colour_word);
        emission = sampled*colour;
        emission_valid = engine_emission_is_resident() && qcm_character_finite3(sampled)
            && qcm_character_finite3(colour);
        if (params.source_emission_frame_scaled != 0u) {
            emission *= params.preview_emission_frame_scale;
            emission_valid = emission_valid && qcm_character_finite(params.preview_emission_frame_scale);
        }
        emission *= params.preview_emission_scale;
        emission_valid = emission_valid && qcm_character_finite(params.preview_emission_scale)
            && qcm_character_finite3(emission);
        emission = min(emission,float3(32752.0,32752.0,32752.0));
    }
    a.material_valid = engine_color_is_resident() && engine_normal_is_resident()
        && (params.source_tint_mask_enabled==0u || engine_tint_mask_is_resident())
        && qcm_character_finite2(s.uv) && local.computed==1u && local.issues==0u
        && normal.computed==1u && normal.issues==0u && emission_valid;
    a.emissive = float3(0.0,0.0,0.0);
    if (a.material_valid) {
        a.albedo = local.layer_rgb;
        a.reflectance = local.alpha_scalar2149;
        a.smoothness = local.smoothness_g;
        a.normal = normal.value;
        a.occlusion = local.visibility_b;
        a.emissive = emission;
    }
    a.opacity = 1.0;
    a.coverage = 1.0;
    a.transmittance = float3(0.0,0.0,0.0);
    if (params.source_rgb_reflectance != 0u) {
        surface_lit_rgb_reflectance(a);
    }
    return a;
}
