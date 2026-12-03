/** @brief D5BFC4 自身文件局部薄层；本次真实 R12 与 LUT 下界由准备链核验。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 mask=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,mask);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    a.opacity=sample_coverage(uv).r*s.color.a;
    a.absorption=min(iw24_native_absorption_unclamped(sample_absorption(uv).rgb,params.native_absorption_words),127.0);
    precise float thickness=f16tof32((params.native_absorption_words.z<<4u)&32752u)*mask.a;
    a.thickness=max(thickness,asfloat(0x3b808081u));
    a.native_back_response=1.0;
    a.native_sequential_destination_coverage=1.0;
    a.native_scalar_destination=0.0;
    // 自身主灯 back9664 以1-G为边界；8141的覆盖 roundtrip 仅属于原生环境项。
    a.native_scatter_colour=0.0; // 自身 C0.bit13clear；不是缺失帧输入的替代值。
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
