/** @brief 自身 World 基础层的静态文件材质；几何切口由实际 World 请求和顶点来源分别核验。 */
PackedLitAttributes evaluate_material(Surface s) {
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    // 初值只是不被读取的局部载体；关闭分支的原常量由自身纯核产生。
    float4 colour=0.0,normal=0.0;
    if((params.surface0_words.x&16u)!=0u){
        colour=sample_color(uv);
    }
    if((params.surface0_words.x&32u)!=0u){
        normal=sample_normal(uv);
    }
    // 保留各自原局部 R38 预载的位置；未消费的分量不制造额外数学以强迫取样。
    float4 angular=sample_native_angular_mask(uv);
    float tint_mask=1.0;
    if((params.surface0_words.x&512u)!=0u){
        tint_mask=sample_native_colour_tint_mask(uv).r;
    }
    iw24_LayerPrimaryFields fields=iw24_unpack_optional_layer_primary_tint_mask(colour,normal,
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular,tint_mask);
    return iw24_layer_primary_surface(s,fields,1.0);
}
