/** @brief PS8fc 自身静态局部响应；分别保留原图遮罩、关闭分支和 mask59392 的 R38 前读。 */
PackedLitAttributes evaluate_material(Surface s) {
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 normal=0.0;
    if((params.surface0_words.x&32u)!=0u){
        normal=sample_normal(uv);
    }
    float tint_mask=1.0;
    if((params.surface0_words.x&512u)!=0u){
        tint_mask=sample_native_colour_tint_mask(uv).r;
    }
    iw24_LayerPrimaryFields fields=iw24_unpack_optional_layer_primary_tint_mask(sample_color(uv),normal,
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv),tint_mask);
    iw24_PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    engine_map_decal_surface(s,a.albedo,a.normal,a.reflectance,a.smoothness,a.native_occlusion);
    if((params.surface0_words.x&64u)!=0u){
        // 自身 bit17-clear 关闭曝光；只输出原 compound selector188 之前的局部 RGB。
        a.emission=iw24_layer_intrinsic_emission(sample_native_intrinsic_emission(uv).rgb,
            params.native_intrinsic_emission_words);
    }
    return a;
}
