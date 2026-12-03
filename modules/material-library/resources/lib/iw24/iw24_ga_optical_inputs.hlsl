// requires: mat_core, iw24_primary_brdf, iw24_packed_native_types, iw24_height_optical_primary
/** @brief 已核单表面光学程序的作者输入；程序资格及固定目的混合由提供方和自身 wrapper 选择。
 * @note 工作台秒值和曝光均为明确请求，不重建原生帧、实例行或贴图语义。
 */
iw24_PackedLitAttributes iw24_evaluate_ga_optical_source_inputs(Surface s,bool absorption_enabled=true){
    uint4 words=params.surface0_words;
    float2 uv=iw24_height3ceb_layer_uv(s.uv,words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    float4 angular=0.0;
    if((words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        words,params.native_angular_words,params.native_surface0_tint_words,angular);
    iw24_HeightOpticalFields optical=(iw24_HeightOpticalFields)0;
    if(absorption_enabled){
        optical=iw24_unpack_height_optical(sample_absorption(uv).rgb,angular,
            words,params.native_angular_words,params.native_ga_optical_words,true);
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    iw24_PackedLitAttributes a=(iw24_PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    a.opacity=s.color.a;
    if((words.x&128u)!=0u)a.opacity=sample_opacity(uv).r*a.opacity;
    a.absorption=min(optical.absorption,127.0);a.thickness=optical.thickness;
    a.native_scatter_colour=optical.scatter_colour;
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    if((words.x&64u)!=0u){
        uint packed=params.native_ga_optical_words.y;
        float3 coefficients=f16tof32(uint3((packed<<4u)&32752u,(packed>>7u)&32752u,(packed>>22u)<<5u));
        a.emission=coefficients*sample_emission(uv).rgb;
        if((words.x&131072u)!=0u)a.emission=params.surface_emission_exposure*a.emission;
    }
    a.transmission_enabled=absorption_enabled?1.0:0.0;
    return a;
}

/** @brief 既有入口在原位执行最终曝光；额外发光调用方在自身混合后保留独立消费者。 */
iw24_PackedLitAttributes iw24_evaluate_ga_optical_inputs(Surface s,bool absorption_enabled=true){
    iw24_PackedLitAttributes a=iw24_evaluate_ga_optical_source_inputs(s,absorption_enabled);
    if((params.native_optical_controls.y&1u)!=0u)a.emission=params.surface_emission_exposure*a.emission;
    return a;
}
