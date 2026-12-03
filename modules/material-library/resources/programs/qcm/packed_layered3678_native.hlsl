// Own PS3678/VSdec131 static first-layer response; all source words and images are provider-qualified.
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    // Each admitted source retains its own R36.bit7/R1.y.bit2 path; no replacement weight is invented.
    float weight=s.color.r;
    if(params.surface_mask_enabled!=0u)weight=sample_surface_mask(s.uv).r*weight;
    if(weight>=asfloat(0x3b808081u)){
        float2 uv1=iw24_static_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control);
        float4 angular1=0.0;
        if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
        float4 colour1=0.0;
        if((params.surface1_words.x&16u)!=0u)colour1=sample_surface1_color(uv1);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(colour1,
            sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
            params.native_surface1_tint_words,angular1);
        if((params.surface1_words.x&15u)==6u){
            fields=iw24_fold_layer_colour2_normal4_primary(fields,layer,params.surface1_words,weight);
        }else{
            fields=iw24_fold_3678_colour1_normal8(fields,layer,params.surface1_words,weight);
        }
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.albedo=fields.colour;a.reflectance=fields.reflectance;a.smoothness=saturate(fields.smoothness);
    float face_sign=params.face_oriented_normal>0.5&&!s.front_facing?-1.0:1.0;
    a.normal=mat_apply_normal(s,float3(local.xy,local.z*face_sign),1.0);
    // Own prepass VS writes TEXCOORDS.z=1, independently from the real RGB layer weights.
    a.opacity=1.0;
    if(params.coverage_map_enabled>0.5){
        float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
        a.opacity=sample_opacity(opacity_uv).r;
    }
    a.native_occlusion=fields.occlusion;a.native_angular_gain=fields.angular_gain;
    a.native_dual_roughness=0.0;a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
