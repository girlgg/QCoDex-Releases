/** @brief 自身 e4e8 的单基础吸收输入；顶点 alpha 的 literal1 由已核 VS 合同发布。 */
PackedLitAttributes evaluate_material(Surface s){
    uint4 words=params.surface0_words;
    float2 uv=iw24_height3ceb_layer_uv(s.uv,words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    float4 angular=0.0;
    if((words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    PackedLitAttributes a=iw24_evaluate_ga_primary_at_sample(s,uv,angular);
    iw24_HeightOpticalFields optical=iw24_unpack_height_optical(sample_absorption(uv).rgb,angular,
        words,params.native_angular_words,params.native_ga_optical_words,true);
    a.absorption=min(optical.absorption,127.0);
    a.thickness=optical.thickness;
    a.native_scatter_colour=optical.scatter_colour;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
