// requires: iw24_packed_decode
float3 iw24_diamond_normal(float4 packed,float strength){float2 ga=strength*(packed.ga*2.0-1.0),xy=float2((ga.x+ga.y)*0.5,(ga.x-ga.y)*0.5);return normalize(float3(xy,1.0-abs(xy.x)-abs(xy.y)));}
float3 iw24_absorption(float3 sampled,float3 tint,float factor){float3 x=sampled*tint;return select(x>0.0,-log(max(x,1e-30))*factor,float3(127,127,127));}
float2 iw24_base_uv(float2 uv,uint4 words){
    float angle=iw24_half2((words.z>>22u)<<5u).x;float2 scale=float2(iw24_half2((words.z<<4u)&32752u).x,iw24_half2((words.z>>7u)&32752u).x),scaled=uv*scale;
    return float2(cos(angle)*scaled.x-sin(angle)*scaled.y,sin(angle)*scaled.x+cos(angle)*scaled.y)+iw24_half2(words.w);
}
float3 iw24_native_absorption(float3 sampled,uint4 words){
    return min(iw24_native_absorption_unclamped(sampled,words),127.0);
}
/** @brief 在调用方独立核验的 UV 上读取同一基础输入；不选择时钟、实例或来源策略。 */
PackedLitAttributes iw24_evaluate_packed_basic_inputs_at_uv(Surface s,float2 uv,bool native_coefficients,uint4 coefficient_words){
    float4 color=sample_color(uv),packed=sample_normal(uv);
    float3 local=native_coefficients?iw24_native_diamond_normal(packed,coefficient_words.y):iw24_diamond_normal(packed,params.normal_strength);
    float tint_weight=params.tint_mask_enabled>0.5?sample_tint_mask(uv).r:1.0;
    float3 albedo=color.rgb*lerp(float3(1,1,1),params.tint,tint_weight);
    float3 emission=sample_emission(uv).rgb*params.emission_coefficients*(params.emission_exposed>0.5?params.surface_emission_exposure:1.0);
    float reflectance=color.a*params.reflectance_scale+params.reflectance_bias,smoothness=packed.r*params.smoothness_scale+params.smoothness_bias;
    if(native_coefficients){
        // These profiles read the original byte multiply/add before the native
        // low-rounded 1/255. Legacy programmes keep their original projection.
        if((params.surface0_words.x&16u)!=0u){
            precise float value=color.a*float(coefficient_words.x&255u);
            value=value+float((coefficient_words.x>>8u)&255u);
            reflectance=value*asfloat(0x3b808080u);
        }
        if((params.surface0_words.x&32u)!=0u){
            precise float value=packed.r*float(coefficient_words.y&255u);
            value=value+float((coefficient_words.y>>8u)&255u);
            smoothness=value*asfloat(0x3b808080u);
        }
    }
    float coverage=sample_opacity(uv).r*s.color.a,thickness=params.thickness,face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;float3 absorption=127.0;
    if(params.transmission_enabled>0.5){
        absorption=iw24_absorption(sample_absorption(uv).rgb,params.absorption_tint,params.absorption_factor);
        if(params.thickness_map_enabled>0.5)thickness=max(sample_thickness_map(uv).a*params.thickness_factor,0.003921568859368563);
        float4 mask=sample_coverage(uv);if(params.coverage_map_enabled>0.5)coverage*=mask.a;
        if(params.layer_enabled>0.5){
            float raw_weight=s.color.r*mask.r,weight=raw_weight>=0.003921568859368563?raw_weight:0.0;
            float4 layer_color=sample_layer_color(uv),layer_packed=sample_layer_normal(uv);float3 layer_local=iw24_diamond_normal(layer_packed,params.layer_normal_strength);
            local=float3(lerp(local.xy,layer_local.xy,weight),local.z);albedo=lerp(albedo,layer_color.rgb*params.layer_tint,weight);
            reflectance=lerp(reflectance,layer_color.a*params.layer_reflectance_scale+params.layer_reflectance_bias,weight);
            smoothness=lerp(smoothness,layer_packed.r*params.layer_smoothness_scale+params.layer_smoothness_bias,weight);
            absorption=lerp(absorption,iw24_absorption(sample_layer_absorption(uv).rgb,params.layer_absorption_tint,params.layer_absorption_factor),weight);
            thickness=lerp(thickness,max(sample_layer_thickness(uv).a*params.layer_thickness_factor,0.003921568859368563),weight);
        }absorption=min(absorption,127.0);
    }
    if(params.native_normal_projection>0.5)local=normalize(float3(local.xy,1.0-0.6*dot(local.xy,local.xy)));
    float3 normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=albedo;a.reflectance=reflectance;a.smoothness=saturate(smoothness);a.normal=normal;
    a.opacity=coverage;a.absorption=absorption;a.thickness=thickness;a.transmission_enabled=params.transmission_enabled;
    a.premultiplied_coverage=params.premultiplied_coverage;a.emission=emission;
    a.output_opacity=iw24_output_opacity(s,a);return a;
}

/** @brief 既有入口保留原 base UV 及解码次序；显式 UV 调用方另行建立其来源合同。 */
PackedLitAttributes iw24_evaluate_packed_basic_inputs(Surface s,bool native_coefficients,uint4 coefficient_words){
    float2 uv=iw24_base_uv(s.uv,params.surface0_words);
    return iw24_evaluate_packed_basic_inputs_at_uv(s,uv,native_coefficients,coefficient_words);
}

PackedLitAttributes iw24_evaluate_packed_basic(Surface s){
    return iw24_evaluate_packed_basic_inputs(s,false,uint4(0u,0u,0u,0u));
}
