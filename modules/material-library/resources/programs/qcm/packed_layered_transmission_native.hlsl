// Own DDBD / C629 field graph. Provider validates each PS/VS/layout and every active image.
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    iw24_HeightOpticalFields optical=iw24_unpack_height_optical(sample_absorption(uv).rgb,angular,
        params.surface0_words,params.native_angular_words,params.native_transmission_optical0,true);
    iw24_TransmissionLayerScalars scalars=iw24_unpack_transmission_scalars(angular,params.surface0_words,
        params.native_angular_words,params.native_transmission_optical0);
    float3 weights=s.color.rgb;
    if(params.surface_mask_enabled!=0u)weights=weights*sample_surface_mask(s.uv).rgb;
    if((params.surface1_words.x|params.surface1_words.y)!=0u){
        float weight=weights.r;
        if(params.surface_mask_enabled==0u&&(params.surface1_words.y&4u)==0u)weight=1.0;
        // Native unordered-less1/255 takes the original skip arm for NaN too.
        if(!isnan(weight)&&weight>=asfloat(0x3b808081u)){
            float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control,
                params.preview_material_time_seconds);
            float4 angular1=0.0;
            if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
            float4 colour1=0.0;
            if((params.surface1_words.x&16u)!=0u)colour1=sample_surface1_color(uv1);
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour1,sample_surface1_normal(uv1),
                params.surface1_words,params.native_surface1_coefficients,params.native_surface1_tint_words,angular1);
            iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sample_surface1_absorption(uv1).rgb,angular1,
                params.surface1_words,params.native_surface1_coefficients,params.native_transmission_optical1,true);
            iw24_TransmissionLayerScalars layer_scalars=iw24_unpack_transmission_scalars(angular1,params.surface1_words,
                params.native_surface1_coefficients,params.native_transmission_optical1);
            if((params.surface1_words.x&12u)==0u){
                fields=iw24_fold_layer_primary(fields,layer,params.surface1_words,weight);
            }else{
                fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface1_words,weight);
            }
            optical=iw24_fold_height_optical(optical,layer_optical,params.surface1_words,weight);
            scalars=iw24_fold_transmission_scalars(scalars,layer_scalars,params.surface1_words,weight);
        }
    }
    if((params.surface2_words.x|params.surface2_words.y)!=0u){
        float weight=weights.g;
        if(params.surface_mask_enabled==0u&&(params.surface2_words.y&4u)==0u)weight=1.0;
        // Native unordered-less1/255 takes the original skip arm for NaN too.
        if(!isnan(weight)&&weight>=asfloat(0x3b808081u)){
            float2 uv2=iw24_height3ceb_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control,
                params.preview_material_time_seconds);
            float4 angular2=0.0;
            if((params.surface2_words.x&63488u)!=0u)angular2=sample_native_surface2_angular_mask(uv2);
            float4 colour2=0.0;
            if((params.surface2_words.x&16u)!=0u)colour2=sample_surface2_color(uv2);
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour2,sample_surface2_normal(uv2),
                params.surface2_words,params.native_surface2_coefficients,params.native_surface2_tint_words,angular2);
            iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sample_surface2_absorption(uv2).rgb,angular2,
                params.surface2_words,params.native_surface2_coefficients,params.native_transmission_optical2,true);
            iw24_TransmissionLayerScalars layer_scalars=iw24_unpack_transmission_scalars(angular2,params.surface2_words,
                params.native_surface2_coefficients,params.native_transmission_optical2);
            if((params.surface2_words.x&12u)==0u){
                fields=iw24_fold_layer_primary(fields,layer,params.surface2_words,weight);
            }else{
                fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface2_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface2_words,weight);
            }
            optical=iw24_fold_height_optical(optical,layer_optical,params.surface2_words,weight);
            scalars=iw24_fold_transmission_scalars(scalars,layer_scalars,params.surface2_words,weight);
        }
    }
    if((params.surface3_words.x|params.surface3_words.y)!=0u){
        float weight=weights.b;
        if(params.surface_mask_enabled==0u&&(params.surface3_words.y&4u)==0u)weight=1.0;
        // Native unordered-less1/255 takes the original skip arm for NaN too.
        if(!isnan(weight)&&weight>=asfloat(0x3b808081u)){
            float2 uv3=iw24_height3ceb_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control,
                params.preview_material_time_seconds);
            float4 angular3=0.0;
            if((params.surface3_words.x&63488u)!=0u)angular3=sample_native_surface3_angular_mask(uv3);
            float4 colour3=0.0;
            if((params.surface3_words.x&16u)!=0u)colour3=sample_surface3_color(uv3);
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour3,sample_surface3_normal(uv3),
                params.surface3_words,params.native_surface3_coefficients,params.native_surface3_tint_words,angular3);
            iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sample_surface3_absorption(uv3).rgb,angular3,
                params.surface3_words,params.native_surface3_coefficients,params.native_transmission_optical3,true);
            iw24_TransmissionLayerScalars layer_scalars=iw24_unpack_transmission_scalars(angular3,params.surface3_words,
                params.native_surface3_coefficients,params.native_transmission_optical3);
            if((params.surface3_words.x&12u)==0u){
                fields=iw24_fold_layer_primary(fields,layer,params.surface3_words,weight);
            }else{
                fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface3_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface3_words,weight);
            }
            optical=iw24_fold_height_optical(optical,layer_optical,params.surface3_words,weight);
            scalars=iw24_fold_transmission_scalars(scalars,layer_scalars,params.surface3_words,weight);
        }
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.surface.albedo=fields.colour;a.surface.reflectance=fields.reflectance;
    a.surface.smoothness=saturate(fields.smoothness);a.surface.normal=mat_apply_normal(s,local,1.0);
    a.surface.opacity=s.color.a;a.surface.emission=0.0;
    a.surface.absorption=min(optical.absorption,127.0);a.surface.thickness=optical.thickness;
    a.surface.native_scatter_colour=optical.scatter_colour;
    a.surface.native_occlusion=fields.occlusion;a.surface.native_angular_gain=fields.angular_gain;
    a.surface.native_additional_diffuse_gain=scalars.additional_diffuse;
    a.surface.transmission_enabled=1.0;a.film=scalars.film;
    a.surface.output_opacity=iw24_output_opacity(s,a);
    return a;
}
