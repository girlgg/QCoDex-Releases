// Packed exponent approximation with explicit floating-point conversion endpoints.
// https://www.w3.org/TR/WGSL/#floating-point-conversion
float height_curve(float sampled,uint4 words,uint4 coeff,float instance){
    float width=packed_half2((coeff.w<<4u)&32752u).x,power=packed_half2((coeff.w>>7u)&32752u).x;
    float threshold=(words.y&1u)!=0u?params.height_default_threshold:instance,edge=(words.y&2u)!=0u?threshold:1.0-threshold;
    float half_width=min(width*0.5,0.5-abs(0.5-edge)),ramp=sampled>edge?1.0:0.0;
    if(half_width!=0.0)ramp=saturate((sampled-edge+half_width)/(2.0*half_width));
    float curved=(words.x&1073741824u)!=0u?4.0*ramp*(1.0-ramp):ramp;
    float exponent=(float(asint(curved))-1065292416.0)*power+1065292416.0;
    if(exponent<=0.0)return 0.0;
    return saturate(asfloat(int(clamp(exponent,-2147483648.0,2147483520.0))));
}
float height_weight(float base,float curve,float total,uint4 words,uint4 control,float ndv){
    float weight=base;if((words.x&536870912u)!=0u)weight*=((words.x&2147483648u)!=0u?total:curve);
    if(params.height_view_enabled!=0u&&(words.y&64u)!=0u){
        float x=saturate((words.y&128u)!=0u?1.0-ndv:ndv),power=packed_half2(control.x).y,scaled=weight*packed_half2(control.y).x;
        if(x==0.0)return power<0.0&&scaled>0.0?1.0:0.0;
        float projected=scaled*exp2(log2(x)*power);weight=projected>0.0?min(projected,1.0):0.0;
    }return weight;
}

PackedLitAttributes evaluate_material(Surface s){
    float2 uv=packed_base_uv(s.uv,params.surface0_words);
    float4 color=sample_color(uv),packed=sample_normal(uv);float3 local=packed_diamond_normal(packed,params.normal_strength);
    float tint_weight=1.0;
    float3 albedo=color.rgb*lerp(float3(1,1,1),params.tint,tint_weight);
    float3 emission=sample_emission(uv).rgb*params.emission_coefficients*(params.emission_exposed>0.5?params.surface_emission_exposure:1.0);
    float reflectance=color.a*params.reflectance_scale+params.reflectance_bias,smoothness=packed.r*params.smoothness_scale+params.smoothness_bias;
    float3 surface_mask=sample_surface_mask(s.uv).rgb,masked_weights=s.color.rgb*surface_mask;
    float3 absorption=127.0;float thickness=params.thickness;
    float4 height_texel=sample_height_map(s.uv);
    float h0=height_curve(height_texel.a,params.height0_words,params.height0_coefficients,params.height_instance_controls.x);
    float h1=height_curve(height_texel.r,params.height1_words,params.height1_coefficients,params.height_instance_controls.y);
    if((params.height1_words.y&256u)!=0u)h1*=(1.0-h0*packed_half2(params.height1_control.z).y)*packed_half2(params.height1_control.z).x*packed_half2(params.height1_control.y).y;
    float h2=height_curve(height_texel.g,params.height2_words,params.height2_coefficients,params.height_instance_controls.z);
    if((params.height2_words.y&256u)!=0u)h2*=(1.0-h0*packed_half2(params.height2_control.z).y)*packed_half2(params.height2_control.z).x*packed_half2(params.height2_control.y).y;
    float h3=height_curve(height_texel.b,params.height3_words,params.height3_coefficients,params.height_instance_controls.w);
    if((params.height3_words.y&256u)!=0u)h3*=(1.0-h0*packed_half2(params.height3_control.z).y)*packed_half2(params.height3_control.z).x*packed_half2(params.height3_control.y).y;
    float height_total=saturate(h0+h1+h2+h3),ndv=dot(s.world_normal,s.view_dir);
    packed_LayerFields fields={albedo,reflectance,smoothness,local.xy,emission,absorption,thickness};
    float2 uv1=packed_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control,params.surface1_normal_coefficients);
    float weight1=params.surface_mask_enabled!=0u?masked_weights.r:((params.surface1_words.y&4u)!=0u?s.color.r:1.0);
    fields=packed_layer_blend(fields,sample_surface1_color(uv1),sample_surface1_normal(uv1),params.surface1_tint,
        sample_surface1_emission(uv1).rgb*params.surface1_emission_coefficients*(params.surface1_emission_exposed>0.5?params.surface_emission_exposure:1.0),
        float3(127,127,127),0.0,params.surface1_coefficients,params.surface1_normal_coefficients.x,params.surface1_words,sample_surface1_opacity(uv1).r,height_weight(weight1,h1,height_total,params.height1_words,params.height1_control,ndv),false);
    float2 uv2=packed_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control,params.surface2_normal_coefficients);
    float weight2=params.surface_mask_enabled!=0u?masked_weights.g:((params.surface2_words.y&4u)!=0u?s.color.g:1.0);
    fields=packed_layer_blend(fields,sample_surface2_color(uv2),sample_surface2_normal(uv2),params.surface2_tint,
        sample_surface2_emission(uv2).rgb*params.surface2_emission_coefficients*(params.surface2_emission_exposed>0.5?params.surface_emission_exposure:1.0),
        float3(127,127,127),0.0,params.surface2_coefficients,params.surface2_normal_coefficients.x,params.surface2_words,sample_surface2_opacity(uv2).r,height_weight(weight2,h2,height_total,params.height2_words,params.height2_control,ndv),false);
    float2 uv3=packed_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control,params.surface3_normal_coefficients);
    float weight3=params.surface_mask_enabled!=0u?masked_weights.b:((params.surface3_words.y&4u)!=0u?s.color.b:1.0);
    fields=packed_layer_blend(fields,sample_surface3_color(uv3),sample_surface3_normal(uv3),params.surface3_tint,
        sample_surface3_emission(uv3).rgb*params.surface3_emission_coefficients*(params.surface3_emission_exposed>0.5?params.surface_emission_exposure:1.0),
        float3(127,127,127),0.0,params.surface3_coefficients,params.surface3_normal_coefficients.x,params.surface3_words,sample_surface3_opacity(uv3).r,height_weight(weight3,h3,height_total,params.height3_words,params.height3_control,ndv),false);
    albedo=fields.albedo;reflectance=fields.reflectance;smoothness=fields.smoothness;emission=fields.emission;local=float3(fields.normal_xy,local.z);
    float coverage=sample_opacity(uv).r*s.color.a;
    if(params.height_prepass!=0u&&(params.height0_words.x&536870912u)!=0u){
        uint4 prepass_words=uint4(params.height0_words.x,params.height0_words.y&~1u,params.height0_words.zw);
        coverage*=height_curve(height_texel.a,prepass_words,params.height0_coefficients,params.height_instance_controls.x);
    }
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    if(params.native_normal_projection>0.5)local=normalize(float3(local.xy,1.0-0.6*dot(local.xy,local.xy)));
    float3 normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    PackedLitAttributes attributes={albedo,reflectance,saturate(smoothness),normal,coverage,absorption,thickness,params.transmission_enabled,params.premultiplied_coverage,0.0,emission};
    attributes.output_opacity=iw24_output_opacity(s,attributes);return attributes;
}
