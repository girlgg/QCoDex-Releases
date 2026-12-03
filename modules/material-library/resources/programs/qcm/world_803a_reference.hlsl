/** @brief 803A 自身文件单层普通输出；MRT1 的原 scalar loss 是直接覆盖平方。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,sample_native_angular_mask(uv));
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.opacity=sample_opacity(uv).r*s.color.a;
    a.output_opacity=a.opacity*a.opacity;
    return a;
}
