/** @brief 自身77c固定R1与R0独立表面；原native255.x由提供方严格要求。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=(PackedLitAttributes)0;
    float2 uv0=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    float4 angular0=sample_native_angular_mask(uv0);
    // Own C0.bit10 is clear; original absorption phi is127 and does not sample R34.
    a.surface0=iw24_weapon_two_surface_inputs(s,sample_color(uv0),sample_normal(uv0),0.0,angular0,
        params.surface0_words,params.native_angular_words,params.native_ga_optical_words,
        params.native_surface0_tint_words,s.color.a);
    float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,params.native_surface1_uv_control,
        params.preview_material_time_seconds);
    float4 angular1=sample_native_surface1_angular_mask(uv1);
    a.surface1=iw24_weapon_two_surface_inputs(s,sample_surface1_color(uv1),sample_surface1_normal(uv1),
        sample_surface1_absorption(uv1).rgb,angular1,params.surface1_words,params.native_surface1_coefficients,
        params.native_surface1_optical_words,params.native_surface1_tint_words,s.color.r);
    a.film0=iw24_thin_film_scalar(angular0.b,params.surface0_words,params.native_ga_optical_words);
    a.film1=iw24_thin_film_scalar(angular1.b,params.surface1_words,params.native_surface1_optical_words);
    a.frame_weight=params.native_weapon_frame_weight;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
