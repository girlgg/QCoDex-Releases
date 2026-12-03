// FF24 PS365ae2f8 / VS8d7a78cf, source152 at t1/s7. Only the exact file-side
// unit branch is admitted. The source binder never publishes an executable
// instance without the real RTT frame, s7 state, packed per-draw coefficients,
// draw exposure and the qualified no-overlay branch. All those inputs are
// required by the manifest; no fallback texture or default coefficient qualifies.
// Local normal XY=0, smoothness=.35, AO=1 and MFP=0 are proven from this source.
// Lighting and the tangent frame use the existing packed_lit preview policy.
PackedLitAttributes evaluate_material(Surface s) {
    float3 lcd = sample_watch_lcd(s.uv).rgb;
    float3 colour = params.watch_instance_color * lcd;
    precise float3 emission = params.watch_rtt_gain * lcd;
    if (params.watch_apply_pre_exposure != 0u) {
        emission = params.watch_pre_exposure * emission;
    }
    // FF24 multiplies these packed instance fields unconditionally here. It has
    // neither the FF25 cb3[32].x multiplier nor its local 32752 emission clamp.
    emission = (params.watch_instance_emission_color * emission) * params.watch_instance_emission_gain;

    PackedLitAttributes a = (PackedLitAttributes)0;
    a.albedo = colour;
    a.reflectance = asfloat(0x3d11e05fu);
    a.smoothness = asfloat(0x3eb33333u);
    a.normal = mat_apply_normal(s, float3(0.0, 0.0, 1.0), 1.0);
    a.opacity = 1.0;
    a.absorption = 127.0;
    a.emission = emission;
    a.output_opacity = iw24_output_opacity(s, a);
    return a;
}
