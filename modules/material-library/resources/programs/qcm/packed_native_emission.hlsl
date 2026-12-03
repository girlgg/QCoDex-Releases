/** @brief PSc52d 的第一活动发光层使用自身动态 UV、原 alpha 混合和两道独立曝光消费者。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_native_emission_inputs(s);
    float2 uv=iw24_emission_animated_uv(s.uv,params.preview_material_time_seconds,
        iw24_half2(params.native_extra_transform.x),iw24_half2(params.native_extra_transform.y),
        iw24_half2(params.native_extra_transform.z),iw24_half2(params.native_extra_transform.w),
        asfloat(params.native_extra_waves.xyz),iw24_half2(params.native_extra_waves.w));
    float4 sampled=sample_native_extra_emission0(uv);
    if(sampled.a>0.0){
        a.emission=iw24_extra_emission_mix(a.emission,sampled,1.0,params.native_extra_tint0,iw24_emission_extra_gain());
    }
    a.emission=iw24_emission_finish(s,a.emission);
    return a;
}
