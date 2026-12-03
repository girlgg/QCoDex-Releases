/** @brief CF85 自身单层普通响应；两条原 primary-frame dot 与单 MRT alpha 均保留。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    precise float normal_x=dot(fields.normal_xy,float2(1.0,0.0));
    precise float normal_y=dot(fields.normal_xy,float2(0.0,1.0));
    fields.normal_xy=float2(normal_x,normal_y);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.opacity=sample_opacity(uv).r*s.color.a;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
