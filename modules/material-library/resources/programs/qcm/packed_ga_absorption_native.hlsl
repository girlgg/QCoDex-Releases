/** @brief PS75ed 自身 BA-energy 单 DV/Beer 响应；预通道 UV 与颜色作者 UV 分开。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_ga_optical_inputs(s);
    float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
    a.opacity=sample_opacity(opacity_uv).r*s.color.a;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
