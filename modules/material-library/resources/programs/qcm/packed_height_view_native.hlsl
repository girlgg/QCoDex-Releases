// Own PS3ceb/VS445 height, view and time consumers; the provider qualifies each original selector.
PackedLitAttributes evaluate_material(Surface s){
    float time=params.preview_material_time_seconds;
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,time);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    float3 emission=0.0;
    if((params.surface0_words.x&64u)!=0u){
        emission=sample_emission(uv).rgb*params.emission_coefficients;
        if((params.surface0_words.x&131072u)!=0u)emission=params.surface_emission_exposure*emission;
    }
    float4 height_texel=sample_height_map(s.uv);
    float3 original_colour=s.color.rgb;
    if(params.surface_mask_enabled!=0u){
        float3 mask=sample_surface_mask(s.uv).rgb;
        original_colour=mask*original_colour;
    }else{
        if((params.surface1_words.y&4u)==0u)original_colour.x=1.0;
        if((params.height2_words.y&4u)==0u)original_colour.y=1.0;
        if((params.height3_words.y&4u)==0u)original_colour.z=1.0;
    }
    if((params.surface1_words.x|params.surface1_words.y)!=0u&&original_colour.x>=asfloat(0x3b808081u)){
        float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control,time);
        float4 angular1=0.0;
        if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
        float4 colour1=0.0;
        if((params.surface1_words.x&16u)!=0u)colour1=sample_surface1_color(uv1);
        iw24_LayerPrimaryFields layer1=iw24_unpack_optional_layer_primary(colour1,
            sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
            params.native_surface1_tint_words,angular1);
        float colour_weight=(params.surface1_words.x&16u)!=0u?original_colour.x:0.0;
        fields.colour=iw24_layer_colour_mode2(fields.colour,layer1.colour,colour_weight);
        fields=iw24_fold_layer_normal4_primary(fields,layer1,params.surface1_words,original_colour.x);
    }
    float cosine=iw24_height3ceb_view_cosine(s.raw_world_normal,s.view_dir);
    float curve2=iw24_height_curve(height_texel.g,params.native_height_reference_thresholds.z,
        f16tof32((params.height2_coefficients.w<<4u)&32752u),
        f16tof32((params.height2_coefficients.w>>7u)&32752u),
        (params.height2_words.y&2u)!=0u,(params.height2_words.x&1073741824u)!=0u);
    precise float weight2=((params.height2_words.x&536870912u)!=0u?curve2:1.0)*original_colour.y;
    weight2=iw24_height3ceb_view_weight(weight2,cosine,params.height2_words,params.height2_control);
    if(weight2>=asfloat(0x3b808081u)){
        float2 uv2=iw24_height3ceb_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control,time);
        float4 angular2=0.0;
        if((params.surface2_words.x&63488u)!=0u)angular2=sample_native_surface2_angular_mask(uv2);
        iw24_LayerPrimaryFields layer2=iw24_unpack_layer_primary(sample_surface2_color(uv2),
            sample_surface2_normal(uv2),params.surface2_words,params.native_surface2_coefficients,
            params.native_surface2_tint_words,angular2);
        fields=iw24_fold_layer_primary(fields,layer2,params.surface2_words,weight2);
        if((params.surface2_words.x&64u)!=0u){
            precise float3 coefficients=params.native_height_reference_emission_gains.x*params.surface2_emission_coefficients;
            precise float3 emitted=coefficients*sample_surface2_emission(uv2).rgb;
            precise float3 delta=emitted-emission;
            delta=weight2*delta;
            emission=delta+emission;
        }
    }
    float curve3=iw24_height_curve(height_texel.b,params.native_height_reference_thresholds.w,
        f16tof32((params.height3_coefficients.w<<4u)&32752u),
        f16tof32((params.height3_coefficients.w>>7u)&32752u),
        (params.height3_words.y&2u)!=0u,(params.height3_words.x&1073741824u)!=0u);
    precise float weight3=((params.height3_words.x&536870912u)!=0u?curve3:1.0)*original_colour.z;
    weight3=iw24_height3ceb_view_weight(weight3,cosine,params.height3_words,params.height3_control);
    float additional_gain=0.0;
    if(weight3>=asfloat(0x3b808081u)){
        float2 uv3=iw24_height3ceb_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control,time);
        float4 angular3=0.0;
        if((params.surface3_words.x&63488u)!=0u)angular3=sample_native_surface3_angular_mask(uv3);
        float4 colour3=0.0;
        if((params.surface3_words.x&16u)!=0u)colour3=sample_surface3_color(uv3);
        iw24_LayerPrimaryFields layer3=iw24_unpack_layer_primary(colour3,
            sample_surface3_normal(uv3),params.surface3_words,params.native_surface3_coefficients,
            params.native_surface3_tint_words,angular3);
        float colour_weight=(params.surface3_words.x&16u)!=0u?weight3:0.0;
        precise float3 colour_delta=layer3.colour-fields.colour;
        precise float3 colour_add=colour_weight*colour_delta;
        fields.colour=colour_add+fields.colour;
        precise float reflectance_delta=layer3.reflectance-fields.reflectance;
        precise float reflectance_add=colour_weight*reflectance_delta;
        fields.reflectance=reflectance_add+fields.reflectance;
        fields=iw24_fold_layer_normal4_primary(fields,layer3,params.surface3_words,weight3);
        if((params.surface3_words.x&32768u)!=0u){
            float mask=(params.surface3_words.x&2097152u)!=0u?1.0:angular3.b;
            precise float gain=f16tof32((params.native_surface3_coefficients.w>>22u)<<5u)*mask;
            additional_gain=weight3*gain;
        }
        if((params.surface3_words.x&64u)!=0u){
            precise float3 coefficients=params.native_height_reference_emission_gains.y*params.surface3_emission_coefficients;
            precise float3 emitted=coefficients*sample_surface3_emission(uv3).rgb;
            precise float3 delta=emitted-emission;
            delta=weight3*delta;
            emission=delta+emission;
        }
    }
    if((params.native_height_view_controls.y&1u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,local,1.0);a.opacity=1.0;a.emission=emission;
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.native_additional_diffuse_gain=additional_gain;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
