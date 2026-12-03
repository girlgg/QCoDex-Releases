// Called by explicitly selected stages; the main template owns the output type.
EngineFragmentOutput engine_fragment(Surface s) {
    MaterialAttributes a = evaluate_material(s);
    float opacity = engine_opacity(a), opacity_ddx = ddx(opacity), opacity_ddy = ddy(opacity);
    uint coverage = 0xffffffffu;
    if (params.engine_alpha_cutoff >= 0.0) {
        coverage = engine_material_coverage(s, opacity, opacity_ddx, opacity_ddy, params.engine_alpha_cutoff);
        if (coverage == 0u) discard;
    }
    float alpha = (params.engine_material_flags & 1u) != 0u ? saturate(opacity) : 1.0;
    bool scene = (params.engine_material_flags & 2u) != 0u;
    float mode = frame.environment.w;
    EngineFragmentOutput output; output.coverage = coverage;
    output.surface_id = engine_material_visibility();
#ifdef QCODEX_FRAGMENT_DEPTH
    output.depth = s.fragment_position.z;
#endif
    output.color = float4(engine_highlight(mode >= 1.0 && mode <= 6.0 ? engine_debug(s, a, mode) : engine_shade(s, a, scene)), alpha);
    return output;
}
