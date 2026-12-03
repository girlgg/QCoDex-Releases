// requires: mat_core, iw24_height_optical_primary
/** @brief 各自原始 GA 基础输入的同责消费者；不创建帧、材质表或实例默认值。
 * @note 时间为提供方显式工作台秒值；各自 PS/VS、原位字段和启用分支由来源资格核验。
 */
/** @brief 接收自身已验证 UV 和角度预载的基础输入，不重复取样或解释来源布局。 */
iw24_PackedLitAttributes iw24_evaluate_ga_primary_at_sample(Surface s,float2 uv,float4 angular){
    uint4 words=params.surface0_words;
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        words,params.native_angular_words,params.native_surface0_tint_words,angular);
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    float sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    iw24_PackedLitAttributes a=(iw24_PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*sign),1.0);
    a.opacity=1.0;
    if(params.coverage_map_enabled>0.5){
        float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,words);
        a.opacity=sample_opacity(opacity_uv).r*s.color.a;
    }
    if((words.x&64u)!=0u){
        a.emission=sample_emission(uv).rgb*params.emission_coefficients;
        if((words.x&131072u)!=0u)a.emission=params.surface_emission_exposure*a.emission;
    }
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    if(params.native_ga_scatter!=0u){
        // Own94f6/7b06 read C8.z@172 for thickness, independently of old C4.w.
        iw24_HeightOpticalFields optical=iw24_unpack_height_optical(0.0,angular,words,
            params.native_angular_words,params.native_ga_optical_words,false);
        a.native_scatter_colour=optical.scatter_colour;
        a.native_scatter_thickness=optical.thickness;
        a.native_dual_roughness=0.0;
        a.native_secondary_smoothness=a.smoothness;
    }
    return a;
}

/** @brief 保留既有 GA 入口的原 UV、预载门和输入解码顺序。 */
iw24_PackedLitAttributes iw24_evaluate_ga_primary(Surface s){
    uint4 words=params.surface0_words;
    float2 uv=iw24_height3ceb_layer_uv(s.uv,words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    float4 angular=0.0;
    if((words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    return iw24_evaluate_ga_primary_at_sample(s,uv,angular);
}
