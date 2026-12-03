// Own PS571 mask/colour2/normal4/mode0 response; source and independent time/default requests are provider-qualified.
PackedLitAttributes evaluate_material(Surface s){
    precise float2 distortion_uv=s.uv*params.distortion_control.zw;
    precise float2 pan=params.preview_material_time_seconds*params.distortion_control.xy;
    distortion_uv=pan+distortion_uv;
    precise float2 disturbance=sample_distortion(distortion_uv).rg*2.0;
    disturbance=disturbance-1.0;
    float seconds=params.preview_material_time_seconds;
    float2 uv=iw24_distorted_reference_uv(s.uv,disturbance,params.distortion_strength.x,
        params.surface0_words,params.native_base_uv_control,seconds);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    float4 colour=1.0,normal=0.0;
    if((params.surface0_words.x&16u)!=0u)colour=sample_color(uv);
    if((params.surface0_words.x&32u)!=0u)normal=sample_normal(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_optional_layer_primary(colour,normal,params.surface0_words,
        params.native_angular_words,params.native_surface0_tint_words,angular);
    // The base E has no native row+52 gain. Original C8.y half coefficients multiply its source sample.
    precise float3 emission=sample_emission(uv).rgb*params.emission_coefficients;
    if((params.surface0_words.x&131072u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float3 weights=sample_surface_mask(s.uv).rgb*s.color.rgb;
    float2 uv1=iw24_distorted_layer_uv(s.uv,disturbance,params.distortion_strength.y,
        params.surface1_words,params.surface1_uv_control,seconds);
    if(weights.r>=asfloat(0x3b808081u)){
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(float4(1,1,1,1),
            sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
            params.native_surface1_tint_words,0.0);
        float colour_weight=(params.surface1_words.x&16u)!=0u?weights.r:0.0;
        fields.colour=iw24_layer_colour_mode2(fields.colour,layer.colour,colour_weight);
        fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface1_words,weights.r);
    }
    float2 uv2=iw24_distorted_layer_uv(s.uv,disturbance,params.distortion_strength.z,
        params.surface2_words,params.surface2_uv_control,seconds);
    if(weights.g>=asfloat(0x3b808081u)){
        float4 angular2=0.0;
        if((params.surface2_words.x&63488u)!=0u)angular2=sample_native_surface2_angular_mask(uv2);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(sample_surface2_color(uv2),
            sample_surface2_normal(uv2),params.surface2_words,params.native_surface2_coefficients,
            params.native_surface2_tint_words,angular2);
        fields=iw24_fold_layer_primary(fields,layer,params.surface2_words,weights.g);
        // Own R2.bit6 is disabled: the original E mode0 weight is literal0, not an instance gain.
        precise float3 delta=0.0-emission;
        delta=0.0*delta;
        emission=delta+emission;
    }
    float2 uv3=iw24_distorted_layer_uv(s.uv,disturbance,params.distortion_strength.w,
        params.surface3_words,params.surface3_uv_control,seconds);
    if(weights.b>=asfloat(0x3b808081u)){
        float4 angular3=0.0;
        if((params.surface3_words.x&63488u)!=0u)angular3=sample_native_surface3_angular_mask(uv3);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(float4(1,1,1,1),float4(0,0,0,0),
            params.surface3_words,params.native_surface3_coefficients,params.native_surface3_tint_words,angular3);
        fields=iw24_fold_layer_primary(fields,layer,params.surface3_words,weights.b);
        // Only own row+124 is an enabled reference gain; coefficient multiplication precedes the source image.
        precise float3 coefficients=params.native_distorted_reference_emission_gain*params.surface3_emission_coefficients;
        precise float3 emitted=coefficients*sample_surface3_emission(uv3).rgb;
        if((params.surface3_words.x&131072u)!=0u)emitted=params.surface_emission_exposure*emitted;
        precise float3 delta=emitted-emission;
        delta=weights.b*delta;
        emission=delta+emission;
    }
    // The own final C36.y.bit0 exposure is distinct from each Rn.bit17 gate above.
    if((params.native_distortion_controls.y&1u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,local,1.0);a.opacity=1.0;a.emission=emission;
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.native_dual_roughness=0.0;a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
