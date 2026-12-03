/** @brief 保留 F854 opaque 第一层 colour0 / normal8、独立连续遮罩和作者滚动响应。
 * @note 提供方另核原始 source33、SH 正反面、opaque 预通道及明确工作台 shader-time 请求。
 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,
        params.native_base_uv_control,params.preview_material_time_seconds);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    // R36.bit7 与 R1.y.bit2 均由该程序资格独立核验；这是原始源 RGB 权重。
    float weight=sample_surface_mask(s.uv).r*s.color.r;
    float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,
        params.surface1_uv_control,params.preview_material_time_seconds);
    // R1.bit7 启用连续 R13 红通道；bit20 关闭，不改成阈值覆盖或最终 alpha。
    weight=sample_surface1_opacity(uv1).r*weight;
    if(weight>=asfloat(0x3b808081u)){
        float4 angular1=sample_native_surface1_angular_mask(uv1);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(sample_surface1_color(uv1),
            sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
            params.native_surface1_tint_words,angular1);
        fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight);
        fields=iw24_fold_layer_normal8_primary(fields,layer,params.surface1_words,weight);
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    float face_sign=!s.front_facing?-1.0:1.0;
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    a.opacity=1.0;
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.native_dual_roughness=0.0;a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
