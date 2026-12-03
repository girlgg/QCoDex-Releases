/** @brief D0C9 自身基础层与双面 normal-column 符号；不执行原生环境 varying。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    float face_sign=s.front_facing?1.0:-1.0;
    return iw24_layer_primary_surface(s,fields,face_sign);
}
