/** @brief PSdafc 自身四条高度曲线、dot4 权重及第三层发光 / 厚度 mode0 合成。
 * @note 原实例阈值、flags 和发光 gain 的参考值须由提供方独立请求供应；不读取伪造的原生行。
 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_optical_source_inputs(s);
    // Own PS944 at raw primary UV is unconditional; inactive R1/R2 still reach dot4.
    float4 sampled=sample_native_height_weights(s.uv).argb;
    uint4 words[4]={params.height0_words,params.height1_words,params.height2_words,params.height3_words};
    uint4 coefficients[4]={params.height0_coefficients,params.height1_coefficients,
        params.height2_coefficients,params.height3_coefficients};
    float4 curves;
    [unroll] for(uint layer=0u;layer<4u;++layer){
        uint packed=coefficients[layer].w;
        curves[layer]=iw24_height_curve(sampled[layer],params.native_height_reference_thresholds[layer],
            f16tof32((packed<<4u)&32752u),f16tof32((packed>>7u)&32752u),
            (words[layer].y&2u)!=0u,(words[layer].x&1073741824u)!=0u);
    }
    precise float total=dot(curves,float4(1.0,1.0,1.0,1.0));
    total=iw24_height_saturate(total);
    // Own COLOR.w is native byte2, canonical material colour.b. Primary opacity uses byte3 separately.
    precise float weight=total*s.color.b;
    // Original fcmp ult skips NaN as well as values below 1/255; ordered >= selects its complement.
    if(weight>=asfloat(0x3b808081u)){
        float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control,
            params.preview_material_time_seconds);
        uint emission_packed=params.native_surface3_optical_words.y;
        float3 emission_coefficients=f16tof32(uint3((emission_packed<<4u)&32752u,
            (emission_packed>>7u)&32752u,(emission_packed>>22u)<<5u));
        precise float3 emitted=params.native_weapon_reference_emission_gain*emission_coefficients;
        emitted=emitted*sample_surface3_emission(uv).rgb;
        if((params.surface3_words.x&131072u)!=0u)emitted=params.surface_emission_exposure*emitted;
        precise float3 emission_delta=emitted-a.emission;
        emission_delta=weight*emission_delta;
        a.emission=emission_delta+a.emission;
        float4 angular=sample_native_surface3_angular_mask(uv);
        precise float thickness=f16tof32((params.native_surface3_optical_words.z<<4u)&32752u)*angular.a;
        thickness=max(thickness,asfloat(0x3b808081u));
        precise float thickness_delta=thickness-a.thickness;
        thickness_delta=weight*thickness_delta;
        a.thickness=thickness_delta+a.thickness;
    }
    if((params.native_optical_controls.y&1u)!=0u)a.emission=params.surface_emission_exposure*a.emission;
    a.native_back_response=1.0;
    // Only the independently qualified ordinary output has literal MRT1.RGB1 and destination0.
    a.native_full_destination_loss=1.0;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
