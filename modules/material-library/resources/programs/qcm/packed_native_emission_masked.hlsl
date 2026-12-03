/** @brief PS57dc 使用自身 R95 两通道扰动、两个独立 extra 图和原切口覆盖。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_native_emission_inputs(s);
    float2 noise_uv=iw24_emission_disturbance_uv(s.uv,params.preview_material_time_seconds,
        iw24_half2(params.native_extra_disturbance_words.x),iw24_half2(params.native_extra_disturbance_words.y));
    float2 disturbance=iw24_emission_disturbance(sample_native_extra_disturbance(noise_uv).rg);
    float2 strength=iw24_half2(params.native_extra_disturbance_words.z);
    float gain=iw24_emission_extra_gain();
    float4 first=sample_native_extra_emission0(iw24_emission_disturbed_uv(s.uv,disturbance,strength.x));
    if(first.a>0.0){
        a.emission=iw24_extra_emission_mix(a.emission,first,1.0,params.native_extra_tint0,gain);
    }
    float4 second=sample_native_extra_emission1(iw24_emission_disturbed_uv(s.uv,disturbance,strength.y));
    if(second.a>0.0){
        a.emission=iw24_extra_emission_mix(a.emission,second,1.0,params.native_extra_tint1,gain);
    }
    a.emission=iw24_emission_finish(s,a.emission);
    return a;
}
