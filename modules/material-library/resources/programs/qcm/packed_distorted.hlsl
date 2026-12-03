PackedLitAttributes evaluate_material(Surface s){
    float2 distortion_uv=s.uv*params.distortion_control.zw+params.distortion_control.xy*params.surface_time;
    float2 disturbance=sample_distortion(distortion_uv).rg*2.0-1.0;
    float2 uv=packed_base_uv(s.uv+disturbance*params.distortion_strength.x,params.surface0_words),opacity_uv=packed_base_uv(s.uv,params.surface0_words);
    float4 color=sample_color(uv),packed=sample_normal(uv);float3 local=packed_diamond_normal(packed,params.normal_strength);
    float tint_weight=1.0;
    float3 albedo=color.rgb*lerp(float3(1,1,1),params.tint,tint_weight);
    float3 emission=sample_emission(uv).rgb*params.emission_coefficients*(params.emission_exposed>0.5?params.surface_emission_exposure:1.0);
    float reflectance=color.a*params.reflectance_scale+params.reflectance_bias,smoothness=packed.r*params.smoothness_scale+params.smoothness_bias;
    float3 surface_mask=sample_surface_mask(s.uv).rgb,masked_weights=s.color.rgb*surface_mask;
    float3 absorption=127.0;float thickness=params.thickness;
    packed_LayerFields fields={albedo,reflectance,smoothness,local.xy,emission,absorption,thickness};
    float2 uv1=packed_layer_uv(s.uv+disturbance*params.distortion_strength.y,params.surface1_words,params.surface1_uv_control,params.surface1_normal_coefficients);
    float weight1=params.surface_mask_enabled!=0u?masked_weights.r:((params.surface1_words.y&4u)!=0u?s.color.r:1.0);
    fields=packed_layer_blend(fields,sample_surface1_color(uv1),sample_surface1_normal(uv1),params.surface1_tint,
        sample_surface1_emission(uv1).rgb*params.surface1_emission_coefficients*(params.surface1_emission_exposed>0.5?params.surface_emission_exposure:1.0),
        float3(127,127,127),0.0,params.surface1_coefficients,params.surface1_normal_coefficients.x,params.surface1_words,sample_surface1_opacity(uv1).r,weight1,false);
    float2 uv2=packed_layer_uv(s.uv+disturbance*params.distortion_strength.z,params.surface2_words,params.surface2_uv_control,params.surface2_normal_coefficients);
    float weight2=params.surface_mask_enabled!=0u?masked_weights.g:((params.surface2_words.y&4u)!=0u?s.color.g:1.0);
    fields=packed_layer_blend(fields,sample_surface2_color(uv2),sample_surface2_normal(uv2),params.surface2_tint,
        sample_surface2_emission(uv2).rgb*params.surface2_emission_coefficients*(params.surface2_emission_exposed>0.5?params.surface_emission_exposure:1.0),
        float3(127,127,127),0.0,params.surface2_coefficients,params.surface2_normal_coefficients.x,params.surface2_words,sample_surface2_opacity(uv2).r,weight2,false);
    float2 uv3=packed_layer_uv(s.uv+disturbance*params.distortion_strength.w,params.surface3_words,params.surface3_uv_control,params.surface3_normal_coefficients);
    float weight3=params.surface_mask_enabled!=0u?masked_weights.b:((params.surface3_words.y&4u)!=0u?s.color.b:1.0);
    fields=packed_layer_blend(fields,sample_surface3_color(uv3),sample_surface3_normal(uv3),params.surface3_tint,
        sample_surface3_emission(uv3).rgb*params.surface3_emission_coefficients*(params.surface3_emission_exposed>0.5?params.surface_emission_exposure:1.0),
        float3(127,127,127),0.0,params.surface3_coefficients,params.surface3_normal_coefficients.x,params.surface3_words,sample_surface3_opacity(uv3).r,weight3,false);
    albedo=fields.albedo;reflectance=fields.reflectance;smoothness=fields.smoothness;emission=fields.emission;local=float3(fields.normal_xy,local.z);
    float coverage=sample_opacity(opacity_uv).r*s.color.a;
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    if(params.native_normal_projection>0.5)local=normalize(float3(local.xy,1.0-0.6*dot(local.xy,local.xy)));
    float3 normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    PackedLitAttributes attributes={albedo,reflectance,saturate(smoothness),normal,coverage,absorption,thickness,params.transmission_enabled,params.premultiplied_coverage,0.0,emission};
    attributes.output_opacity=iw24_output_opacity(s,attributes);return attributes;
}
