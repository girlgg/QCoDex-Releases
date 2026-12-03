// PS87/B001 shares the complete ordered material fold. Current file inputs
// and Native obligations are authoritative; runtime tables/writers unknown.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_ps87_layers_result folded = qcm_ps87_layers_fold(s);
    if (!folded.valid) {return qcm_ps87_reference_invalid(s);}
    return qcm_ps87_b001_reference_attributes(s,folded.carrier,params.prefix_words);
}

// Selected private colour entry: standard vertex and wire entries stay
// unchanged. Strict instance replay permits only opaque coverage1/trans0.
// Keep material diagnostics and selection highlight exactly once; only lit
// mode invokes the own IBL wrapper. The global HDR pipeline tone maps later.
EngineFragmentOutput map_ps87_b001_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    SurfaceLitAttributes a = evaluate_material(s);
    precise float view_mode = frame.environment.w;
    precise float3 color = ((float3)(0.0));
    if (view_mode>=1.0&&view_mode<=6.0) {
        color=engine_debug(s,a,view_mode);
    }else{
        color=qcm_ps87_b001_reference_shade(s,a,params.prefix_words);
    }
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),
        0xffffffffu);
}