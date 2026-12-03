/** @brief 保留现有 raster/ray 入口；真实位置只由已核同源 Source31 缓冲纯核计算。 */
float3 d2d_source_position(uint vertex){
    return iw24_smodel_buffer_position(vertex);
}
VertexOutput d2d_source_vertex(VertexInput input,uint vertex:SV_VertexID){
    return iw24_smodel_source_vertex(input,vertex);
}
float d2d_reference_mask(Surface s){
    float cutoff=asfloat(0x3f008081u);
    float mask=sample_opacity(iw24_distorted_prepass_uv(s.uv,params.surface0_words)).r;
    float binary=mask<cutoff?0.0:1.0;
    return binary*s.color.a>cutoff?1.0:0.0;
}
/** @brief D2D 自身静态局部层与真实双面 normal-column 符号；不选择原生帧模式。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    float face_sign=s.front_facing?1.0:-1.0;
    iw24_PackedLitAttributes a=iw24_layer_primary_surface(s,fields,face_sign);
    if((params.surface0_words.x&64u)!=0u){
        // 仅资格通过的原 C8.y 与 R8：这是原 sensor197 之前的 intrinsic RGB。
        // 两个原生曝光分支均由精确原字关闭，不为 cb3[4] 或197制造值。
        a.emission=iw24_layer_intrinsic_emission(sample_native_intrinsic_emission(uv).rgb,
            params.native_intrinsic_emission_words);
    }
    a.opacity=d2d_reference_mask(s);
    a.output_opacity=a.opacity;
    return a;
}
