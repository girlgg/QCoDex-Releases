/** @brief FA19 自身单位文件覆盖；原双 MRT loss1 以独立不透明参考颜色表示，不借另一 PS 的 alpha 公式。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    precise float normal_x=dot(fields.normal_xy,float2(1.0,0.0));
    precise float normal_y=dot(fields.normal_xy,float2(0.0,1.0));
    fields.normal_xy=float2(normal_x,normal_y);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.opacity=1.0;
    a.output_opacity=1.0;
    return a;
}
