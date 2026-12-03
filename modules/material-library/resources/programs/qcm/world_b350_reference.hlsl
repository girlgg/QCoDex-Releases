/** @brief B350 自身文件两层、真实第二 UV/颜色和法线变换；不选择原生场景或帧模式。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv0=iw24_static_layer_uv(s.uv_layers[0],params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv0),sample_normal(uv0),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv0));
    float2 uv1=iw24_static_layer_uv(s.uv_layers[1],params.surface1_words,params.surface1_uv_control);
    float weight=s.color.g;
    if((params.surface1_words.x&256u)!=0u){
        weight=qcm_map_layer_height_weight(sample_surface1_weight_curve(uv1).r,weight,
            params.surface1_coefficients.w);
    }
    if((params.surface1_words.x&128u)!=0u){
        weight=sample_surface1_weight_mask(uv1).r*weight;
    }
    if(weight>=asfloat(0x3b808081u)){
        float tint=1.0;
        if((params.surface1_words.x&512u)!=0u){
            tint=sample_surface1_colour_tint_mask(uv1).r;
        }
        iw24_LayerPrimaryFields layer=iw24_unpack_layer_primary_tint_mask(sample_surface1_color(uv1),
            sample_surface1_normal(uv1),params.surface1_words,params.surface1_coefficients,
            params.surface1_tint_words,sample_surface1_angular_mask(uv1),tint);
        // 原 present +68 平面逐顶点解码、插值；不能将这两个 dot2 改为 identity。
        float4 frame=s.normal_transforms[0];
        float2 transformed=float2(dot(layer.normal_xy,frame.xy),dot(layer.normal_xy,frame.zw));
        layer.normal_xy=transformed;
        if((params.surface1_words.x&12u)==4u){
            fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight);
            fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface1_words,weight);
        }else{
            fields=iw24_fold_layer_primary(fields,layer,params.surface1_words,weight);
        }
    }
    iw24_PackedLitAttributes surface=iw24_layer_primary_surface(s,fields,1.0);
    engine_map_decal_surface(s,surface.albedo,surface.normal,surface.reflectance,surface.smoothness,surface.native_occlusion);
    return surface;
}
