// Each PS qualifies its own complete source, ordinary optical output and actual first emission layer.
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_optical_source_inputs(s);
    float4 first=sample_native_extra_emission0(s.uv);
    if(first.a>0.0){
        uint4 raw=params.native_extra_curve0_words;
        float2 uv=iw24_emission_curve_uv(raw,params.preview_material_time_seconds);
        float sampled=native_extra_curve0_texture.SampleLevel(native_extra_curve0_sampler,uv,0.0).r;
        float curve=iw24_emission_curve(sampled,raw);
        float gain=iw24_emission_gain(params.native_extra_controls,params.surface_emission_exposure);
        a.emission=iw24_extra_emission_mix(a.emission,first,curve,params.native_extra_tint0,gain);
    }
    // This final exposure is independent from C108.bit0 and follows the complete extra/base mixture.
    if((params.native_optical_controls.y&1u)!=0u)a.emission=params.surface_emission_exposure*a.emission;
    // Own de9043/c394 do not route Sigma into a negative-NL back response.
    a.native_back_response=0.0;
    a.native_sequential_destination_coverage=0.0;
    a.native_scalar_destination=1.0;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
