/** @brief F4A8 自身单层单 MRT 文件局部响应；无 COLOR 输入，曝光只进入原 E 消费者。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_optional_layer_primary(sample_color(uv),0.0,
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.opacity=sample_opacity(uv).r;
    a.output_opacity=iw24_output_opacity(s,a);
    a.emission=iw24_layer_intrinsic_emission(sample_native_intrinsic_emission(uv).rgb,
        params.native_intrinsic_emission_words);
    a.emission=params.surface_emission_exposure*a.emission;
    return a;
}
