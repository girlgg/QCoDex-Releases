/** @brief A02F 自身两层与原 R13 权重；VS/PS 无 COLOR，原 literal1 不是缺流默认值。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv0=iw24_static_layer_uv(s.uv_layers[0],params.surface0_words,params.native_base_uv_control);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv0),sample_normal(uv0),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv0));
    float2 uv1=iw24_static_layer_uv(s.uv_layers[1],params.surface1_words,params.surface1_uv_control);
    precise float weight=sample_surface1_weight_mask(uv1).r*1.0;
    if(weight>=asfloat(0x3b808081u)){
        iw24_LayerPrimaryFields layer=iw24_unpack_layer_primary(sample_surface1_color(uv1),
            sample_surface1_normal(uv1),params.surface1_words,params.surface1_coefficients,
            params.surface1_tint_words,sample_surface1_angular_mask(uv1));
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
    return iw24_layer_primary_surface(s,fields,1.0);
}
