EngineFragmentOutput fs_main(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input, front_facing);
    MaterialAttributes a = evaluate_material(s);
#ifdef QCODEX_MAP_PROJECTED_WEATHER
    if (draw.state.z != 0u) {
        iw24_apply_projected_weather(s, input.clip_position.xy, frame.map_weather.xyz,
            a.reflectance, a.smoothness, a.albedo, a.normal);
    }
#endif
    float opacity = engine_opacity(a);
    float opacity_ddx = ddx(opacity);
    float opacity_ddy = ddy(opacity);
    EngineFragmentOutput output;
    output.surface_id = engine_material_visibility();
    output.coverage = 0xffffffffu;
    if (params.engine_alpha_cutoff >= 0.0) {
        output.coverage = engine_coverage(opacity, opacity_ddx, opacity_ddy, params.engine_alpha_cutoff);
        if (output.coverage == 0u) discard;
    }
    float alpha = (params.engine_material_flags & 1u) != 0u ? saturate(opacity) : 1.0;
    bool scene = (params.engine_material_flags & 2u) != 0u;
    float view_mode = frame.environment.w;
    if (view_mode >= 1.0 && view_mode <= 6.0) output.color = float4(engine_highlight(engine_debug(s, a, view_mode)), alpha);
    else output.color = float4(engine_highlight(engine_shade(s, a, scene)), alpha);
    return output;
}
