/** @brief 7F9D 自身有限单层薄层；仅在源与几何已证明普通 discard 保留时执行。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 mask=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,mask);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.opacity=s.color.a;
    a.absorption=min(iw24_native_absorption_unclamped(sample_absorption(uv).rgb,params.native_absorption_words),127.0);
    precise float thickness=f16tof32((params.native_absorption_words.z<<4u)&32752u)*mask.a;
    a.thickness=max(thickness,asfloat(0x3b808081u));
    a.native_back_response=1.0;
    a.native_sequential_destination_coverage=1.0;
    a.native_scalar_destination=1.0;
    // 主灯 backDV 使用9717，直接以1-G为边界；8194的覆盖 roundtrip 仅属于原生环境项。
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
