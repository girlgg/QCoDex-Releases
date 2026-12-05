/** @brief 81445E 自身 colour1 乘法；反射率保留 base，normal 模式独立选择。 */
iw24_LayerPrimaryFields material_fold_81445(iw24_LayerPrimaryFields base,
    iw24_LayerPrimaryFields layer,uint4 words,float weight){
    if((words.x&3u)==0u){
        base=iw24_fold_layer_colour0_primary(base,layer,words,weight);
    }else{
        float colour_weight=(words.x&16u)!=0u?weight:0.0;
        precise float3 delta=layer.colour-1.0;
        precise float3 add=colour_weight*delta;
        precise float3 factor=add+1.0;
        base.colour=factor*base.colour;
    }
    if((words.x&12u)==4u){
        return iw24_fold_layer_normal4_primary(base,layer,words,weight);
    }
    return iw24_fold_layer_normal0_primary(base,layer,words,weight);
}
/** @brief 折叠 81445E 色模式 0 的原层发光，使用通过高度与连续遮罩后的真实权重。 */
float3 material_fold_81445_emission(float3 base,float3 layer,float weight){
    precise float3 delta=layer-base;
    precise float3 weighted_delta=delta*weight;
    return base+weighted_delta;
}
/** @brief 只执行自身三个真实文件层；原生环境、屏幕与当前 draw 保持独立边界。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv0=iw24_static_layer_uv(s.uv_layers[0],params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv0),sample_normal(uv0),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv0));
    float3 emission=0.0;
    float2 uv1=iw24_static_layer_uv(s.uv_layers[1],params.surface1_words,params.surface1_uv_control);
    float weight1=s.color.g;
    if((params.surface1_words.x&256u)!=0u){
        weight1=qcm_map_layer_height_weight(sample_surface1_weight_curve(uv1).r,weight1,params.surface1_coefficients.w);
    }
    if((params.surface1_words.x&128u)!=0u){
        weight1=sample_surface1_weight_mask(uv1).r*weight1;
    }
    if(weight1>=asfloat(0x3b808081u)){
        iw24_LayerPrimaryFields layer=iw24_unpack_layer_primary(sample_surface1_color(uv1),sample_surface1_normal(uv1),
            params.surface1_words,params.surface1_coefficients,params.surface1_tint_words,
            sample_surface1_angular_mask(uv1));
        float4 frame=s.normal_transforms[0];
        layer.normal_xy=float2(dot(layer.normal_xy,frame.xy),dot(layer.normal_xy,frame.zw));
        fields=material_fold_81445(fields,layer,params.surface1_words,weight1);
        if((params.surface1_words.x&64u)!=0u){
            float3 layer_emission=iw24_layer_intrinsic_emission(sample_surface1_intrinsic_emission(uv1).rgb,
                params.surface1_intrinsic_emission_words);
            emission=material_fold_81445_emission(emission,layer_emission,weight1);
        }
    }
    float2 uv2=iw24_static_layer_uv(s.uv_layers[2],params.surface2_words,params.surface2_uv_control);
    float weight2=s.color.b;
    if((params.surface2_words.x&256u)!=0u){
        weight2=qcm_map_layer_height_weight(sample_surface2_weight_curve(uv2).r,weight2,params.surface2_coefficients.w);
    }
    if((params.surface2_words.x&128u)!=0u){
        weight2=sample_surface2_weight_mask(uv2).r*weight2;
    }
    if(weight2>=asfloat(0x3b808081u)){
        iw24_LayerPrimaryFields layer=iw24_unpack_layer_primary(sample_surface2_color(uv2),sample_surface2_normal(uv2),
            params.surface2_words,params.surface2_coefficients,params.surface2_tint_words,
            sample_surface2_angular_mask(uv2));
        float4 frame=s.normal_transforms[1];
        layer.normal_xy=float2(dot(layer.normal_xy,frame.xy),dot(layer.normal_xy,frame.zw));
        fields=material_fold_81445(fields,layer,params.surface2_words,weight2);
        if((params.surface2_words.x&64u)!=0u){
            float3 layer_emission=iw24_layer_intrinsic_emission(sample_surface2_intrinsic_emission(uv2).rgb,
                params.surface2_intrinsic_emission_words);
            emission=material_fold_81445_emission(emission,layer_emission,weight2);
        }
    }
    PackedLitAttributes surface=iw24_layer_primary_surface(s,fields,1.0);
    surface.emission=emission;
    // 原 PS81445E 在三层求值后用与 B350 相同的投影遮罩和表面合成。
    engine_map_decal_surface(s,surface.albedo,surface.normal,surface.reflectance,surface.smoothness,surface.native_occlusion);
    return surface;
}
