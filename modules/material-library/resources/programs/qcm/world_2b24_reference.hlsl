/** @brief 2B24 自身固定阈值、独立预通道 UV 与三列同号朝向的 World 文件局部响应。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    fields.normal_xy=float2(dot(fields.normal_xy,float2(1.0,0.0)),dot(fields.normal_xy,float2(0.0,1.0)));
    float face_sign=s.front_facing?1.0:-1.0;
    fields.normal_xy=fields.normal_xy*face_sign;
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,face_sign);
    float mask=sample_opacity(iw24_distorted_prepass_uv(s.uv,params.surface0_words)).r;
    a.opacity=mask<asfloat(0x3f008081u)?0.0:1.0;
    a.output_opacity=a.opacity;
    return a;
}
