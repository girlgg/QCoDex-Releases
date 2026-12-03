// Own BF4e / VS906 source-local graph. Undefined power and unresolved source34 sampling do not execute this entry.
PackedLitAttributes evaluate_material(Surface s){
    float seconds=params.preview_material_time_seconds;
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,seconds);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    float film=iw24_thin_film_scalar(angular.a,params.surface0_words,params.native_film0_words);
    float3 emission=0.0;
    if((params.surface0_words.x&64u)!=0u){
        emission=sample_emission(uv).rgb*params.emission_coefficients;
        if((params.surface0_words.x&131072u)!=0u)emission=params.surface_emission_exposure*emission;
    }
    float height=sample_height_map(s.uv).r;
    float mask=s.color.r;
    if(params.surface_mask_enabled!=0u)mask=sample_surface_mask(s.uv).r*mask;
    else if((params.height1_words.y&4u)==0u)mask=1.0;
    float curve=1.0;
    if((params.height1_words.x&536870912u)!=0u){
        curve=iw24_height_curve(height,params.native_height_reference_thresholds.y,
            f16tof32((params.height1_coefficients.w<<4u)&32752u),
            f16tof32((params.height1_coefficients.w>>7u)&32752u),
            (params.height1_words.y&2u)!=0u,(params.height1_words.x&1073741824u)!=0u);
    }
    precise float weight=curve*mask;
    if(weight>=asfloat(0x3b808081u)){
        float2 uv1=iw24_height3ceb_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control,seconds);
        float4 angular1=0.0;
        if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
        float4 colour1=0.0;
        if((params.surface1_words.x&16u)!=0u)colour1=sample_surface1_color(uv1);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour1,sample_surface1_normal(uv1),
            params.surface1_words,params.native_surface1_coefficients,params.native_surface1_tint_words,angular1);
        fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight);
        fields=iw24_fold_layer_normal8_primary(fields,layer,params.surface1_words,weight);
        if((params.surface1_words.x&16384u)!=0u){
            precise float gain=weight*layer.angular_gain;
            fields.angular_gain=gain+fields.angular_gain;
        }
        film=iw24_fold_thin_film(film,iw24_thin_film_scalar(angular1.a,params.surface1_words,params.native_film1_words),
            params.surface1_words,weight);
        if((params.surface1_words.x&64u)!=0u){
            precise float3 coefficient=params.native_height_reference_emission_gains.x*params.surface1_emission_coefficients;
            precise float3 emitted=coefficient*sample_surface1_emission(uv1).rgb;
            precise float3 delta=emitted-emission;
            delta=weight*delta;
            emission=delta+emission;
        }
    }
    if((params.native_height_variant_controls.y&1u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.surface.albedo=fields.colour;a.surface.reflectance=fields.reflectance;a.surface.smoothness=saturate(fields.smoothness);
    a.surface.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    a.surface.opacity=1.0;a.surface.emission=emission;a.surface.native_occlusion=fields.occlusion;
    a.surface.native_angular_gain=fields.angular_gain;a.film=film;
    a.surface.output_opacity=iw24_output_opacity(s,a);
    return a;
}
