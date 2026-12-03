// PS99c7614 / VSd0fa, strictly qualified unit source. The complete projected
// local recurrence is preserved by the source proof; its current active fields
// reduce to N.xy=0, G=0x3eb33333, AO=1, MFP=0 and side amount/presence=0.
// Native C/S/E are supplied separately below. No raster shaded RGB is a BSDF input.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.opacity = 1.0;
    a.coverage = 1.0;
    a.occlusion = 1.0;
    a.smoothness = asfloat(0x3eb33333u);
    a.reflectance = asfloat(0x3d11e05fu);
    a.side.rgb = 1.0;

    // The file-source owner rejects this programme before execution whenever
    // its native frame inputs are absent. The same readiness test prevents a
    // missing runtime LCD from becoming a zero/neutral image in another caller.
    if (params.watch_frame_ready != 1u || !engine_watch_lcd_is_resident()) {
        a.material_valid = false;
        return a;
    }

    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,
        s.world_tangent.xyz, s.world_tangent.w, s.front_facing, params.prefix.y, float2(0.0, 0.0));
    float3 lcd = sample_watch_lcd(s.uv).rgb;
    float3 colour = params.watch_instance_color * lcd;
    precise float3 emission = params.watch_rtt_gain * lcd;
    if (params.watch_apply_pre_exposure != 0u) {
        emission = params.watch_pre_exposure * emission;
    }
    emission = params.watch_emissive_scale * emission;
    emission = min(emission, 32752.0);
    if (params.watch_allow_instance_emission != 0u && params.watch_instance_emission_selected != 0u) {
        emission = (params.watch_instance_emission_color * emission) * params.watch_instance_emission_gain;
    }

    a.albedo = colour;
    a.normal = normal.value;
    a.emissive = emission;
    a.material_valid = normal.computed == 1u && normal.issues == 0u
        && qcm_character_finite3(lcd) && qcm_character_finite3(colour)
        && qcm_character_finite3(params.watch_rtt_gain)
        && qcm_character_finite(params.watch_pre_exposure)
        && qcm_character_finite(params.watch_emissive_scale)
        && qcm_character_finite3(params.watch_instance_emission_color)
        && qcm_character_finite(params.watch_instance_emission_gain)
        && qcm_character_finite3(emission);
    // Recompute the native per-RGB split from the actual LCD/instance C and the
    // independently proven constant base S. Ray transport evaluates this same source.
    surface_lit_rgb_reflectance(a);
    return a;
}
