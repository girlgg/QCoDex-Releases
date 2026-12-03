// Own PSdc608/PS1c1ce authored local inputs; scene substitutions remain outside this request.
PackedLitAttributes evaluate_material(Surface s){
    float time=params.preview_material_time_seconds;
    precise float2 distortion_uv=params.distortion_control.zw*s.uv;
    precise float2 distortion_phase=time*params.distortion_control.xy;
    distortion_uv=distortion_phase+distortion_uv;
    precise float2 disturbance=sample_distortion(distortion_uv).rg*2.0;
    disturbance=disturbance-1.0;
    float2 uv=iw24_distorted_reference_uv(s.uv,disturbance,params.distortion_strength.x,
        params.surface0_words,params.native_base_uv_control,time);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    precise float3 emission=sample_emission(uv).rgb*params.emission_coefficients;
    float weight=s.color.r;
    if((params.native_distorted_controls.x&128u)!=0u)weight=sample_surface_mask(s.uv).r*weight;
    if(weight>=asfloat(0x3b808081u)){
        float2 uv1=iw24_distorted_layer_uv(s.uv,disturbance,params.distortion_strength.y,
            params.surface1_words,params.surface1_uv_control,time);
        float4 angular1=0.0;
        if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
        iw24_LayerPrimaryFields layer=iw24_unpack_layer_primary(sample_surface1_color(uv1),
            sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
            params.native_surface1_tint_words,angular1);
        if((params.surface1_words.x&3u)==1u){
            float colour_weight=(params.surface1_words.x&16u)!=0u?weight:0.0;
            fields.colour=iw24_layer_colour_mode1(fields.colour,layer.colour,colour_weight);
            fields=iw24_fold_layer_normal8_primary(fields,layer,params.surface1_words,weight);
        }else{
            fields=iw24_fold_layer_primary(fields,layer,params.surface1_words,weight);
        }
    }
    if(params.native_distorted_extra_enabled!=0u){
        float4 sampled=sample_native_extra_emission(s.uv);
        if(sampled.a>0.0){
            float2 curve_uv=iw24_emission_curve_uv(params.native_distorted_extra_curve,time);
            float curve_sample=native_extra_curve_texture.SampleLevel(native_extra_curve_sampler,
                engine_physical_uv(curve_uv,engine_native_extra_curve_metrics()),0.0).r;
            float curve=iw24_emission_curve(curve_sample,params.native_distorted_extra_curve);
            float gain=asfloat(params.native_distorted_extra_gain.x);
            if((params.native_distorted_extra_gain.w&1u)!=0u)gain=params.surface_emission_exposure*gain;
            emission=iw24_extra_emission_mix(emission,sampled,curve,
                params.native_distorted_extra_tint,gain);
        }
    }
    // Own C36.y.bit0 follows every layer and extra-emission fold, separately from C108.w.bit0.
    if((params.native_distorted_controls.y&1u)!=0u)emission=params.surface_emission_exposure*emission;
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    a.opacity=1.0;
    if(params.coverage_map_enabled>0.5){
        float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
        a.opacity=sample_opacity(opacity_uv).r*s.color.a;
    }
    a.emission=emission;a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
