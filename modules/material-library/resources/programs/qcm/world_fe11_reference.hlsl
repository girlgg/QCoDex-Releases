/** @brief FE11 自身入口使用独立核验的同源 Source31 位置纯核；旧符号不授予固定阈值资格。 */
VertexOutput fe11_source_vertex(VertexInput input, uint vertex : SV_VertexID) {
    return iw24_smodel_source_vertex(input, vertex);
}
/** @brief 共用 ray adapter 的位置入口；自身完整来源资格仍由 FE11 独立核验。 */
float3 d2d_source_position(uint vertex) {
    return iw24_smodel_buffer_position(vertex);
}
/** @brief 只消费自身原文件局部 RGB；恒一覆盖率已在真实输入准备中证明。 */
PackedLitAttributes evaluate_material(Surface s) {
    float2 uv = iw24_static_layer_uv(s.uv, params.surface0_words, params.native_base_uv_control);
    float4 colour = 0.0, normal = 0.0;
    if ((params.surface0_words.x & 16u) != 0u) {
        colour = sample_color(uv);
    }
    if ((params.surface0_words.x & 32u) != 0u) {
        normal = sample_normal(uv);
    }
    iw24_LayerPrimaryFields fields = iw24_unpack_optional_layer_primary(colour, normal,
        params.surface0_words, params.native_angular_words, params.native_surface0_tint_words,
        sample_native_angular_mask(uv));
    PackedLitAttributes a = iw24_layer_primary_surface(s, fields, 1.0);
    a.emission = iw24_layer_intrinsic_emission(sample_native_intrinsic_emission(uv).rgb,
        params.native_intrinsic_emission_words);
    a.output_opacity = 1.0;
    return a;
}
