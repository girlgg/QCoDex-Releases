PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_primary(s);
    uint4 controls=params.native_extra_controls;
    float seconds=params.preview_material_time_seconds;
    float gain=iw24_emission_gain(controls,params.surface_emission_exposure);
    float2 disturbance=0.0;
    if(params.native_ga_extra_has_disturbance!=0u){
        uint4 raw=params.native_extra_disturbance_controls;
        float2 uv=iw24_emission_disturbance_uv(s.uv,seconds,iw24_half2(raw.x),iw24_half2(raw.y));
        disturbance=iw24_emission_disturbance(sample_native_extra_disturbance(uv).rg);
    }
    float2 uv0=s.uv;
    if((controls.w&1024u)!=0u){
        uint4 transform=params.native_extra_transform,waves=params.native_extra_waves;
        uv0=iw24_emission_animated_uv(s.uv,seconds,iw24_half2(transform.x),iw24_half2(transform.y),
            iw24_half2(transform.z),iw24_half2(transform.w),asfloat(waves.xyz),iw24_half2(waves.w));
    }
    if(params.native_ga_extra_has_disturbance!=0u){
        uv0=iw24_emission_disturbed_uv(uv0,disturbance,iw24_half2(params.native_extra_disturbance_controls.z).x);
    }
    float4 first=sample_native_extra_emission0(uv0);
    if(first.a>0.0){
        float curve=1.0;
        if((controls.w&65536u)!=0u){
            uint4 raw=params.native_extra_curve0_words;
            float2 uv=iw24_emission_curve_uv(raw,seconds);
            float sampled=native_extra_curve0_texture.SampleLevel(native_extra_curve0_sampler,uv,0.0).r;
            curve=iw24_emission_curve(sampled,raw);
        }
        a.emission=iw24_extra_emission_mix(a.emission,first,curve,params.native_extra_tint0,gain);
    }
    if((controls.w&32u)!=0u){
        float2 uv1=s.uv;
        if(params.native_ga_extra_has_disturbance!=0u){
            uv1=iw24_emission_disturbed_uv(uv1,disturbance,iw24_half2(params.native_extra_disturbance_controls.z).y);
        }
        float4 second=sample_native_extra_emission1(uv1);
        if(second.a>0.0){
            float curve=1.0;
            if((controls.w&131072u)!=0u){
                uint4 raw=params.native_extra_curve1_words;
                float2 uv=iw24_emission_curve_uv(raw,seconds);
                float sampled=native_extra_curve1_texture.SampleLevel(native_extra_curve1_sampler,uv,0.0).r;
                curve=iw24_emission_curve(sampled,raw);
            }
            a.emission=iw24_extra_emission_mix(a.emission,second,curve,params.native_extra_tint1,gain);
        }
    }
    if(params.native_ga_extra_has_mask!=0u){
        a.emission=sample_native_extra_mask(s.uv).r*a.emission;
    }
    if((params.native_emission_controls.y&1u)!=0u)a.emission=params.surface_emission_exposure*a.emission;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
