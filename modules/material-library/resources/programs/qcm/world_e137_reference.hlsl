/** @brief E137 自身 RGB 双源单层；只在本次源与单位参考覆盖的实际 loss 正界内执行。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 mask=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,mask);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,s.front_facing?1.0:-1.0);
    a.opacity=s.color.a;
    a.absorption=min(iw24_native_absorption_unclamped(sample_absorption(uv).rgb,params.native_absorption_words),127.0);
    precise float thickness=f16tof32((params.native_absorption_words.z<<4u)&32752u)*mask.a;
    a.thickness=max(thickness,asfloat(0x3b808081u));
    a.native_back_response=1.0;
    a.native_sequential_destination_coverage=1.0;
    a.native_scalar_destination=0.0;
    // 自身主灯 backDV 的9680取8153=1-G；8154..57 coverage roundtrip 只属于原生环境项。
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
