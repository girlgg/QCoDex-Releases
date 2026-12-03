/** @brief PS82fc 自身四曲线与第三层静态 colour0 / normal0、normal8 响应。
 * @note 阈值和 gain 来自独立的 uninstanced reference 请求；不创建原生实例 row。
 */
float weapon_height_curve(float texel,uint4 words,uint4 coefficients,float threshold){
    return iw24_height_curve(texel,threshold,
        f16tof32((coefficients.w<<4u)&32752u),f16tof32((coefficients.w>>7u)&32752u),
        (words.y&2u)!=0u,(words.x&1073741824u)!=0u);
}
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    // R51 原预读取，以及 total-height 在 R1/R2 输出关闭时仍消费的各自原曲线。
    float4 heights=sample_height_map(s.uv);
    float4 curves=float4(
        weapon_height_curve(heights.a,params.height0_words,params.height0_coefficients,params.native_height_reference_thresholds.x),
        weapon_height_curve(heights.r,params.height1_words,params.height1_coefficients,params.native_height_reference_thresholds.y),
        weapon_height_curve(heights.g,params.height2_words,params.height2_coefficients,params.native_height_reference_thresholds.z),
        weapon_height_curve(heights.b,params.height3_words,params.height3_coefficients,params.native_height_reference_thresholds.w));
    float total=iw24_height_saturate(dot(curves,float4(1,1,1,1)));
    float colour_weight=(params.height3_words.y&4u)!=0u?sample_surface_mask(s.uv).b*s.color.b:1.0;
    float curve=(params.height3_words.x&2147483648u)!=0u?total:curves.w;
    precise float weight=curve*colour_weight;
    float3 emission=0.0;
    // 原 unordered-less 拒绝：NaN 同样不能进入附加层。
    if(weight>=asfloat(0x3b808081u)){
        float2 uv3=iw24_static_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control);
        float4 colour=0.0,normal=0.0;
        if((params.surface3_words.x&16u)!=0u)colour=sample_surface3_color(uv3);
        if((params.surface3_words.x&32u)!=0u)normal=sample_surface3_normal(uv3);
        float4 angular3=sample_native_surface3_angular_mask(uv3);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour,normal,
            params.surface3_words,params.native_surface3_coefficients,params.native_surface3_tint_words,angular3);
        if((params.surface3_words.x&12u)==8u){
            fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface3_words,weight);
            fields=iw24_fold_layer_normal8_primary(fields,layer,params.surface3_words,weight);
            float angular_weight=(params.surface3_words.x&16384u)!=0u?weight:0.0;
            precise float added=angular_weight*layer.angular_gain;
            fields.angular_gain=added+fields.angular_gain;
        }else{
            fields=iw24_fold_layer_primary(fields,layer,params.surface3_words,weight);
        }
        if((params.surface3_words.x&64u)!=0u){
            precise float3 coefficients=params.native_height_reference_third_emission_gain*params.surface3_emission_coefficients;
            precise float3 emitted=coefficients*sample_surface3_emission(uv3).rgb;
            precise float3 delta=emitted-emission;
            delta=weight*delta;
            emission=delta+emission;
        }
    }
    if((params.native_weapon_height_controls.y&1u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,local,1.0);a.opacity=1.0;a.emission=emission;
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
