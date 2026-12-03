/** @brief 7DF5 自身静态基础层；不执行后层、原生屏幕替换或帧光照输入。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    return iw24_layer_primary_surface(s,fields,1.0);
}
