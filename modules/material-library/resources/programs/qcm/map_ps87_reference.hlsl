// Own PS87 reference projection. Full host/source/matcher replay is authoritative.
// Four compiled ordinals share the current native fold and file operands.
// NoScreen, dual classification, NoOverlay/NoWeather, static reference frame,
// analytic light/LUT/SamplerState and ordered finite-FP are independent policies.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_ps87_layers_result folded = qcm_ps87_layers_fold(s);
    if (!folded.valid) {return qcm_ps87_reference_invalid(s);}
    return qcm_ps87_projection_attributes(s,folded.carrier,params.prefix_words);
}

// The native prefix chooses encoded response or literal Burley response.
// A separate preview program and instance qualification are unnecessary.
EngineFragmentOutput ps87_layered_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    SurfaceLitAttributes a = evaluate_material(s);
    precise float3 color = ((float3)(0));
    precise float mode = frame.environment.w;
    if (mode>=1.0&&mode<=6.0) {color=engine_debug(s,a,mode);}
    else {color=qcm_ps87_projection_shade(s,a,params.prefix_words);}
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}