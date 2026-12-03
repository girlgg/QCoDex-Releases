// PS6461, D1F6 and 3F8C each use their own qualified source-local layers.
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,params.preview_material_time_seconds);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    float3 weights=s.color.rgb;
    if(params.surface_mask_enabled!=0u)weights=weights*sample_surface_mask(s.uv).rgb;
    if((params.surface1_words.x|params.surface1_words.y)!=0u){
        float weight=weights.r;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control,params.preview_material_time_seconds);
            float4 angular1=0.0;
            if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
            float4 colour1=0.0;
            if((params.surface1_words.x&16u)!=0u)colour1=sample_surface1_color(uv1);
            iw24_LayerPrimaryFields layer1=iw24_unpack_optional_layer_primary(colour1,
                sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
                params.native_surface1_tint_words,angular1);
            if((params.surface1_words.x&15u)==6u){
                fields=iw24_fold_layer_colour2_normal4_primary(fields,layer1,params.surface1_words,weight);
            }else if((params.surface1_words.x&15u)==4u){
                fields=iw24_fold_layer_colour0_primary(fields,layer1,params.surface1_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer1,params.surface1_words,weight);
            }else if((params.surface1_words.x&15u)==7u){
                fields=iw24_fold_layer_normal4_primary(fields,layer1,params.surface1_words,weight);
            }else if((params.surface1_words.x&15u)==8u){
                fields=iw24_fold_layer_colour0_primary(fields,layer1,params.surface1_words,weight);
                fields=iw24_fold_layer_normal8_primary(fields,layer1,params.surface1_words,weight);
            }else{
                fields=iw24_fold_layer_primary(fields,layer1,params.surface1_words,weight);
            }
        }
    }
    if((params.surface2_words.x|params.surface2_words.y)!=0u){
        float weight=weights.g;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv2=iw24_height3ceb_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control,params.preview_material_time_seconds);
            float4 angular2=0.0;
            if((params.surface2_words.x&63488u)!=0u)angular2=sample_native_surface2_angular_mask(uv2);
            float4 colour2=0.0;
            if((params.surface2_words.x&16u)!=0u)colour2=sample_surface2_color(uv2);
            iw24_LayerPrimaryFields layer2=iw24_unpack_optional_layer_primary(colour2,
                sample_surface2_normal(uv2),params.surface2_words,params.native_surface2_coefficients,
                params.native_surface2_tint_words,angular2);
            if((params.surface2_words.x&15u)==6u){
                fields=iw24_fold_layer_colour2_normal4_primary(fields,layer2,params.surface2_words,weight);
            }else if((params.surface2_words.x&15u)==4u){
                fields=iw24_fold_layer_colour0_primary(fields,layer2,params.surface2_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer2,params.surface2_words,weight);
            }else{
                fields=iw24_fold_layer_primary(fields,layer2,params.surface2_words,weight);
            }
        }
    }
    if((params.surface3_words.x|params.surface3_words.y)!=0u){
        float weight=weights.b;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv3=iw24_height3ceb_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control,params.preview_material_time_seconds);
            float4 angular3=0.0;
            if((params.surface3_words.x&63488u)!=0u)angular3=sample_native_surface3_angular_mask(uv3);
            float4 colour3=0.0;
            if((params.surface3_words.x&16u)!=0u)colour3=sample_surface3_color(uv3);
            iw24_LayerPrimaryFields layer3=iw24_unpack_optional_layer_primary(colour3,
                sample_surface3_normal(uv3),params.surface3_words,params.native_surface3_coefficients,
                params.native_surface3_tint_words,angular3);
            if((params.surface3_words.x&15u)==6u){
                fields=iw24_fold_layer_colour2_normal4_primary(fields,layer3,params.surface3_words,weight);
            }else if((params.surface3_words.x&15u)==4u){
                fields=iw24_fold_layer_colour0_primary(fields,layer3,params.surface3_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer3,params.surface3_words,weight);
            }else{
                fields=iw24_fold_layer_primary(fields,layer3,params.surface3_words,weight);
            }
        }
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,local,1.0);a.opacity=1.0;
    if(params.coverage_map_enabled>0.5){
        float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
        a.opacity=sample_opacity(opacity_uv).r*s.color.a;
    }
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    if(params.native_multichannel_dual_roughness!=0u){
        a.native_secondary_smoothness=saturate(a.smoothness*asfloat(0x3fbae148u));
        a.smoothness=a.smoothness*asfloat(0x3f4ccccdu);
        a.native_dual_roughness=1.0;
    }
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
