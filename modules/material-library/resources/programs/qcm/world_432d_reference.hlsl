/** @brief 432D 自身两层均采真实主 UV；两个 identity dot2 和 literal1 权重来自原 PS。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv0=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv0),sample_normal(uv0),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv0));
    fields.normal_xy=float2(dot(fields.normal_xy,float2(1.0,0.0)),dot(fields.normal_xy,float2(0.0,1.0)));
    float2 uv1=iw24_static_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control);
    iw24_LayerPrimaryFields layer=iw24_unpack_layer_primary(sample_surface1_color(uv1),
        sample_surface1_normal(uv1),params.surface1_words,params.surface1_coefficients,
        params.surface1_tint_words,sample_surface1_angular_mask(uv1));
    layer.normal_xy=float2(dot(layer.normal_xy,float2(1.0,0.0)),dot(layer.normal_xy,float2(0.0,1.0)));
    fields=iw24_fold_layer_primary(fields,layer,params.surface1_words,1.0);
    return iw24_layer_primary_surface(s,fields,1.0);
}
