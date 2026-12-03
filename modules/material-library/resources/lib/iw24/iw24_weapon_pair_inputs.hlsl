// requires: iw24_layered_primary, iw24_height_optical_primary, iw24_thin_film_primary, iw24_weapon_pair_primary
/** @brief 把自身局部字段还原到原几何 T/B/N；两组各自完成原 1-0.6*x² 再两次归一化。 */
float3 iw24_weapon_pair_normal(Surface s,float2 xy){
    precise float squared=dot(xy,xy);
    precise float z=1.0-0.6*squared;
    return mat_apply_normal(s,normalize(float3(xy,z)),1.0);
}
/** @brief 仅已核 selector3 的两原组；新 flags 参考权限先在提供方核验，原生实例行不进入本函数。 */
PackedLitAttributes iw24_evaluate_weapon_pair_source(Surface s){
    PackedLitAttributes a=(PackedLitAttributes)0;
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields lower=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    iw24_HeightOpticalFields lower_optical=iw24_unpack_height_optical(0.0,angular,params.surface0_words,
        params.native_angular_words,params.native_pair_optical0,true);
    a.lower.albedo=lower.colour;a.lower.reflectance=lower.reflectance;
    a.lower.smoothness=saturate(lower.smoothness);a.lower.normal=iw24_weapon_pair_normal(s,lower.normal_xy);
    a.lower.opacity=1.0;a.lower.native_occlusion=lower.occlusion;a.lower.native_angular_gain=lower.angular_gain;
    a.lower.absorption=min(lower_optical.absorption,127.0);a.lower.thickness=lower_optical.thickness;
    float lower_film_mask=(params.surface0_words.x&2097152u)!=0u?1.0:angular.b;
    a.lower_film=iw24_thin_film_scalar(lower_film_mask,params.surface0_words,params.native_pair_optical0);
    float2 uv3=iw24_static_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control);
    float4 angular3=sample_native_surface3_angular_mask(uv3);
    iw24_LayerPrimaryFields upper=iw24_unpack_optional_layer_primary(0.0,sample_surface3_normal(uv3),
        params.surface3_words,params.native_surface3_coefficients,params.native_surface3_tint_words,angular3);
    // Own first-group no-colour phi is RGB0, unlike a later layer's multiplicative no-colour identity1.
    upper.colour=0.0;
    iw24_HeightOpticalFields upper_optical=iw24_unpack_height_optical(sample_surface3_absorption(uv3).rgb,
        angular3,params.surface3_words,params.native_surface3_coefficients,params.native_pair_optical3,true);
    a.upper.albedo=upper.colour;a.upper.reflectance=upper.reflectance;
    a.upper.smoothness=saturate(upper.smoothness);a.upper.normal=iw24_weapon_pair_normal(s,upper.normal_xy);
    a.upper.opacity=1.0;a.upper.native_occlusion=upper.occlusion;a.upper.native_angular_gain=upper.angular_gain;
    a.upper.absorption=min(upper_optical.absorption,127.0);a.upper.thickness=upper_optical.thickness;
    float upper_film_mask=(params.surface3_words.x&2097152u)!=0u?1.0:angular3.b;
    a.upper_film=iw24_thin_film_scalar(upper_film_mask,params.surface3_words,params.native_pair_optical3);
    // Native map.B * original COLOR.w, then the own R3 R-mask; COLOR.w is canonical material colour.b.
    precise float weight=sample_native_pair_weights(s.uv).b*s.color.b;
    weight=sample_surface3_mask(uv3).r*weight;
    a.upper_weight=weight;
    a.anisotropic=0u;
    a.lower.output_opacity=1.0;a.upper.output_opacity=1.0;
    return a;
}
