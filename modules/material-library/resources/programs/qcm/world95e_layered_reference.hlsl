/** @brief 自身基础模式逐层消费真实参考颜色通道；不重建原生当前页表或逐绘制状态。 */
PackedLitAttributes evaluate_material(Surface s) {
    float3 layer_weights=s.color.gba;
    if((params.native_world_controls.x&128u)!=0u){
        // 原 R50 使用未变换的主 UV；先乘 COLOR.gba，再逐层选 mask 或 literal1。
        layer_weights=sample_native_colour_preload(s.uv).rgb*layer_weights;
        layer_weights.x=(params.surface1_words.y&4u)!=0u?layer_weights.x:1.0;
        layer_weights.y=(params.surface2_words.y&4u)!=0u?layer_weights.y:1.0;
        layer_weights.z=(params.surface3_words.y&4u)!=0u?layer_weights.z:1.0;
    }
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float tint_mask=1.0;
    if((params.surface0_words.x&512u)!=0u){
        tint_mask=sample_native_colour_tint_mask(uv).r;
    }
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary_tint_mask(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,
        sample_native_angular_mask(uv),tint_mask);
    float weight1=layer_weights.x;
    if(params.native_layer_count>1u){
        float2 uv1=iw24_static_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control);
        // 原曲线和连续遮罩先于最终权重阈值；其它已核字保持原权重。
        if((params.surface1_words.x&256u)!=0u){
            weight1=qcm_map_layer_height_weight(sample_surface1_weight_curve(uv1).r,
                weight1,params.surface1_coefficients.z);
        }
        if((params.surface1_words.x&128u)!=0u){
            weight1=sample_surface1_weight_mask(uv1).r*weight1;
        }
        if(weight1>=asfloat(0x3b808081u)){
            float4 colour=0.0;
            if((params.surface1_words.x&16u)!=0u){
                colour=sample_surface1_color(uv1);
            }
            float4 angular=0.0;
            if((params.surface1_words.x&59392u)!=0u){
                angular=sample_surface1_angular_mask(uv1);
            }
            float4 packed_normal=sample_surface1_normal(uv1);
            iw24_LayerPrimaryFields layer;
            if((params.surface1_words.x&201326592u)!=0u){
                layer=iw24_unpack_layer_remap_primary(colour,packed_normal,params.surface1_words,
                    params.surface1_coefficients,params.surface1_tint_words,
                    params.surface1_uv_control,angular,1.0);
            }else{
                layer=iw24_unpack_optional_layer_primary(colour,packed_normal,params.surface1_words,
                    params.surface1_coefficients,params.surface1_tint_words,angular);
            }
            if((params.surface1_words.x&15u)==6u){
                fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface1_words,weight1);
            }else if((params.surface1_words.x&12u)==4u){
                if((params.surface1_words.x&3u)==0u){
                    fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight1);
                }
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface1_words,weight1);
            }else{
                fields=iw24_fold_layer_primary(fields,layer,params.surface1_words,weight1);
            }
        }
    }
    float weight2=layer_weights.y;
    if(params.native_layer_count>2u){
        float2 uv2=iw24_static_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control);
        // 原曲线和连续遮罩先于最终权重阈值；其它已核字保持原权重。
        if((params.surface2_words.x&256u)!=0u){
            weight2=qcm_map_layer_height_weight(sample_surface2_weight_curve(uv2).r,
                weight2,params.surface2_coefficients.z);
        }
        if((params.surface2_words.x&128u)!=0u){
            weight2=sample_surface2_weight_mask(uv2).r*weight2;
        }
        if(weight2>=asfloat(0x3b808081u)){
            float4 colour=0.0;
            if((params.surface2_words.x&16u)!=0u){
                colour=sample_surface2_color(uv2);
            }
            float4 angular=0.0;
            if((params.surface2_words.x&59392u)!=0u){
                angular=sample_surface2_angular_mask(uv2);
            }
            float4 packed_normal=sample_surface2_normal(uv2);
            iw24_LayerPrimaryFields layer;
            if((params.surface2_words.x&201326592u)!=0u){
                layer=iw24_unpack_layer_remap_primary(colour,packed_normal,params.surface2_words,
                    params.surface2_coefficients,params.surface2_tint_words,
                    params.surface2_uv_control,angular,1.0);
            }else{
                layer=iw24_unpack_optional_layer_primary(colour,packed_normal,params.surface2_words,
                    params.surface2_coefficients,params.surface2_tint_words,angular);
            }
            if((params.surface2_words.x&15u)==6u){
                fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface2_words,weight2);
            }else if((params.surface2_words.x&12u)==4u){
                if((params.surface2_words.x&3u)==0u){
                    fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface2_words,weight2);
                }
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface2_words,weight2);
            }else{
                fields=iw24_fold_layer_primary(fields,layer,params.surface2_words,weight2);
            }
        }
    }
    float weight3=layer_weights.z;
    if(params.native_layer_count>3u&&weight3>=asfloat(0x3b808081u)){
        float2 uv3=iw24_static_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control);
        float4 colour=0.0;
        if((params.surface3_words.x&16u)!=0u){
            colour=sample_surface3_color(uv3);
        }
        float4 angular=0.0;
        if((params.surface3_words.x&59392u)!=0u){
            angular=sample_surface3_angular_mask(uv3);
        }
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour,
            sample_surface3_normal(uv3),params.surface3_words,params.surface3_coefficients,
            params.surface3_tint_words,angular);
        if((params.surface3_words.x&15u)==6u){
            fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface3_words,weight3);
        }else if((params.surface3_words.x&12u)==4u){
            // 自身 colour3 不执行颜色折叠；normal4 按原权重相加法线。
            fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface3_words,weight3);
        }else{
            fields=iw24_fold_layer_primary(fields,layer,params.surface3_words,weight3);
        }
    }
    return iw24_layer_primary_surface(s,fields,1.0);
}
