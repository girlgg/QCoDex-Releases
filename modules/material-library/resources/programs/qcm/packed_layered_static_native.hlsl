// Own PSf854/46ea static colour2/normal4 profiles; provider-qualified source words and requests.
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    // Both exact source profiles request R50 and retain the original per-channel byte-colour product.
    float3 weights=sample_surface_mask(s.uv).rgb*s.color.rgb;
    if((params.surface1_words.x|params.surface1_words.y)!=0u){
        float weight=weights.r;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv1=iw24_static_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control);
            // Layer colour/angular enable bits are clear in each admitted original source.
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(0.0,
                sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
                params.native_surface1_tint_words,0.0);
            fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface1_words,weight);
        }
    }
    if((params.surface2_words.x|params.surface2_words.y)!=0u){
        float weight=weights.g;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv2=iw24_static_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control);
            // Layer colour/angular enable bits are clear in each admitted original source.
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(0.0,
                sample_surface2_normal(uv2),params.surface2_words,params.native_surface2_coefficients,
                params.native_surface2_tint_words,0.0);
            fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface2_words,weight);
        }
    }
    if((params.surface3_words.x|params.surface3_words.y)!=0u){
        float weight=weights.b;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv3=iw24_static_layer_uv(s.uv,params.surface3_words,params.surface3_uv_control);
            // Layer colour/angular enable bits are clear in each admitted original source.
            iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(0.0,
                sample_surface3_normal(uv3),params.surface3_words,params.native_surface3_coefficients,
                params.native_surface3_tint_words,0.0);
            fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface3_words,weight);
        }
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    a.opacity=1.0;
    if(params.coverage_map_enabled>0.5){
        float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
        // Own0d84/8a96 keeps actual source alpha; this is not the3678 literal-one producer.
        a.opacity=sample_opacity(opacity_uv).r*s.color.a;
    }
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.native_dual_roughness=0.0;a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
