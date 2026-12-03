/** @brief 3fd 自身静态基础层与原 C8/R8 intrinsic RGB；不选择原生传感或曝光帧模式。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    iw24_PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.emission=iw24_layer_intrinsic_emission(sample_native_intrinsic_emission(uv).rgb,
        params.native_intrinsic_emission_words);
    return a;
}
