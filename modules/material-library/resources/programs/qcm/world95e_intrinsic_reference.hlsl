/** @brief 95E 独立静止固有发光域，原 C8.y/R8 顺序与现有自身局部核分别保留。 */
PackedLitAttributes evaluate_material(Surface s) {
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 colour=sample_color(uv);
    float4 normal=sample_normal(uv);
    precise float3 intrinsic=iw24_layer_intrinsic_emission(sample_native_intrinsic_emission(uv).rgb,
        params.native_intrinsic_emission_words);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_optional_layer_primary_tint_mask(colour,normal,
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular,1.0);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.emission=intrinsic;
    return a;
}
