// Own55b2 SSS and7fa/ae18 Beer graph boundaries are separately provider-qualified.
PackedLitAttributes evaluate_material(Surface s){
    bool beer=params.native_height_beer!=0u;
    float seconds=params.preview_material_time_seconds;
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,seconds);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    float3 absorption_sample=0.0;
    if(beer&&(params.surface0_words.x&1024u)!=0u)absorption_sample=sample_native_height_absorption0(uv).rgb;
    iw24_HeightOpticalFields optical=iw24_unpack_height_optical(absorption_sample,angular,
        params.surface0_words,params.native_angular_words,params.native_optical0_words,beer);
    float3 emission=0.0;
    if((params.surface0_words.x&64u)!=0u){
        emission=sample_emission(uv).rgb*params.emission_coefficients;
        if((params.surface0_words.x&131072u)!=0u)emission=params.surface_emission_exposure*emission;
    }
    float4 heights=sample_height_map(s.uv);
    float3 colour=s.color.rgb;
    if(params.surface_mask_enabled!=0u){
        colour=sample_surface_mask(s.uv).rgb*colour;
    }else{
        if((params.height1_words.y&4u)==0u)colour.r=1.0;
        if((params.height2_words.y&4u)==0u)colour.g=1.0;
        if((params.height3_words.y&4u)==0u)colour.b=1.0;
    }
    if((params.height1_words.x|params.height1_words.y)!=0u){
        float curve=1.0;
        if((params.height1_words.x&536870912u)!=0u){
            curve=iw24_height_curve(heights.r,params.native_height_reference_thresholds.y,
                f16tof32((params.height1_coefficients.w<<4u)&32752u),
                f16tof32((params.height1_coefficients.w>>7u)&32752u),
                (params.height1_words.y&2u)!=0u,(params.height1_words.x&1073741824u)!=0u);
        }
        precise float weight=curve*colour.r;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control,seconds);
            float4 angular1=0.0;
            if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
            float4 colour1=0.0;
            if((params.surface1_words.x&16u)!=0u)colour1=sample_surface1_color(uv1);
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour1,
                sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
                params.native_surface1_tint_words,angular1);
            if((params.surface1_words.x&262144u)!=0u){
                layer.normal_xy=iw24_native_secondary_normal(layer.normal_xy,params.native_height_secondary_frame_word);
            }
            if((params.surface1_words.x&12u)==4u){
                fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface1_words,weight);
            }else{
                fields=iw24_fold_layer_primary(fields,layer,params.surface1_words,weight);
            }
            float3 sampled_absorption=0.0;
            if(beer&&(params.surface1_words.x&1024u)!=0u)sampled_absorption=sample_native_height_absorption1(uv1).rgb;
            iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sampled_absorption,angular1,
                params.surface1_words,params.native_surface1_coefficients,params.native_optical1_words,beer);
            optical=iw24_fold_height_optical(optical,layer_optical,params.surface1_words,weight);
            if((params.surface1_words.x&64u)!=0u){
                precise float3 coefficient=params.native_height_reference_emission_gains.x*params.surface1_emission_coefficients;
                precise float3 emitted=coefficient*sample_surface1_emission(uv1).rgb;
                precise float3 delta=emitted-emission;
                delta=weight*delta;
                emission=delta+emission;
            }
        }
    }
    if((params.height2_words.x|params.height2_words.y)!=0u){
        float curve=1.0;
        if((params.height2_words.x&536870912u)!=0u){
            curve=iw24_height_curve(heights.g,params.native_height_reference_thresholds.z,
                f16tof32((params.height2_coefficients.w<<4u)&32752u),
                f16tof32((params.height2_coefficients.w>>7u)&32752u),
                (params.height2_words.y&2u)!=0u,(params.height2_words.x&1073741824u)!=0u);
        }
        precise float weight=curve*colour.g;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv2=iw24_height3ceb_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control,seconds);
            float4 angular2=0.0;
            if((params.surface2_words.x&63488u)!=0u)angular2=sample_native_surface2_angular_mask(uv2);
            float4 colour2=0.0;
            if((params.surface2_words.x&16u)!=0u)colour2=sample_surface2_color(uv2);
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour2,
                sample_surface2_normal(uv2),params.surface2_words,params.native_surface2_coefficients,
                params.native_surface2_tint_words,angular2);
            if((params.surface2_words.x&262144u)!=0u){
                layer.normal_xy=iw24_native_secondary_normal(layer.normal_xy,params.native_height_secondary_frame_word);
            }
            if((params.surface2_words.x&12u)==4u){
                fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface2_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface2_words,weight);
            }else{
                fields=iw24_fold_layer_primary(fields,layer,params.surface2_words,weight);
            }
            float3 sampled_absorption=0.0;
            if(beer&&(params.surface2_words.x&1024u)!=0u)sampled_absorption=sample_native_height_absorption2(uv2).rgb;
            iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sampled_absorption,angular2,
                params.surface2_words,params.native_surface2_coefficients,params.native_optical2_words,beer);
            optical=iw24_fold_height_optical(optical,layer_optical,params.surface2_words,weight);
            if((params.surface2_words.x&64u)!=0u){
                precise float3 coefficient=params.native_height_reference_emission_gains.y*params.surface2_emission_coefficients;
                precise float3 emitted=coefficient*sample_surface2_emission(uv2).rgb;
                precise float3 delta=emitted-emission;
                delta=weight*delta;
                emission=delta+emission;
            }
        }
    }
    if((params.height3_words.x|params.height3_words.y)!=0u){
        float curve=1.0;
        if((params.height3_words.x&536870912u)!=0u){
            curve=iw24_height_curve(heights.b,params.native_height_reference_thresholds.w,
                f16tof32((params.height3_coefficients.w<<4u)&32752u),
                f16tof32((params.height3_coefficients.w>>7u)&32752u),
                (params.height3_words.y&2u)!=0u,(params.height3_words.x&1073741824u)!=0u);
        }
        precise float weight=curve*colour.b;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv3=iw24_height3ceb_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control,seconds);
            float4 angular3=0.0;
            if((params.surface3_words.x&63488u)!=0u)angular3=sample_native_surface3_angular_mask(uv3);
            float4 colour3=0.0;
            if((params.surface3_words.x&16u)!=0u)colour3=sample_surface3_color(uv3);
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour3,
                sample_surface3_normal(uv3),params.surface3_words,params.native_surface3_coefficients,
                params.native_surface3_tint_words,angular3);
            if((params.surface3_words.x&262144u)!=0u){
                layer.normal_xy=iw24_native_secondary_normal(layer.normal_xy,params.native_height_secondary_frame_word);
            }
            if((params.surface3_words.x&12u)==4u){
                fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface3_words,weight);
                fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface3_words,weight);
            }else{
                fields=iw24_fold_layer_primary(fields,layer,params.surface3_words,weight);
            }
            float3 sampled_absorption=0.0;
            if(beer&&(params.surface3_words.x&1024u)!=0u)sampled_absorption=sample_native_height_absorption3(uv3).rgb;
            iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sampled_absorption,angular3,
                params.surface3_words,params.native_surface3_coefficients,params.native_optical3_words,beer);
            optical=iw24_fold_height_optical(optical,layer_optical,params.surface3_words,weight);
            if((params.surface3_words.x&64u)!=0u){
                precise float3 coefficient=params.native_height_reference_emission_gains.z*params.surface3_emission_coefficients;
                precise float3 emitted=coefficient*sample_surface3_emission(uv3).rgb;
                precise float3 delta=emitted-emission;
                delta=weight*delta;
                emission=delta+emission;
            }
        }
    }
    if((params.native_height_variant_controls.y&1u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;
    float smoothness=saturate(fields.smoothness);
    a.smoothness=smoothness*asfloat(0x3f4ccccdu);
    a.native_secondary_smoothness=saturate(smoothness*asfloat(0x3fbae148u));
    a.native_dual_roughness=1.0;
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    a.opacity=1.0;
    if(params.coverage_map_enabled>0.5){
        float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
        a.opacity=sample_opacity(opacity_uv).r*s.color.a;
    }
    a.emission=emission;a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    // Original Beer shaders clamp only after every local optical layer fold.
    a.absorption=min(optical.absorption,127.0);
    a.thickness=optical.thickness;a.native_scatter_thickness=optical.thickness;
    a.native_scatter_colour=optical.scatter_colour;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
