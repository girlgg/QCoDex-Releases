// Actual PS9f7c static mode0 layers; each original selector and source producer is provider-qualified.
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=0.0;
    if((params.surface0_words.x&63488u)!=0u)angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    // The original resource51 declaration and full source image remain required.
    float4 height_texel=sample_height_map(s.uv);
    float3 emission=0.0;
    if((params.height1_words.x|params.height1_words.y)!=0u){
        float width=f16tof32((params.height1_coefficients.w<<4u)&32752u);
        float power=f16tof32((params.height1_coefficients.w>>7u)&32752u);
        float curve=iw24_height_curve(height_texel.r,params.native_height_reference_thresholds.y,width,power,
            (params.height1_words.y&2u)!=0u,(params.height1_words.x&1073741824u)!=0u);
        float colour_weight=(params.height1_words.y&4u)!=0u?s.color.r:1.0;
        precise float weight=curve*colour_weight;
        if(weight>=asfloat(0x3b808081u)){
            float2 uv1=iw24_static_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control);
            float4 angular1=0.0;
            if((params.surface1_words.x&63488u)!=0u)angular1=sample_native_surface1_angular_mask(uv1);
            iw24_LayerPrimaryFields layer1=iw24_unpack_layer_primary(sample_surface1_color(uv1),
                sample_surface1_normal(uv1),params.surface1_words,params.native_surface1_coefficients,
                params.native_surface1_tint_words,angular1);
            fields=iw24_fold_layer_primary(fields,layer1,params.surface1_words,weight);
            if((params.surface1_words.x&64u)!=0u){
                precise float3 coefficients=params.native_height_reference_first_emission_gain*params.surface1_emission_coefficients;
                precise float3 emitted=coefficients*sample_surface1_emission(uv1).rgb;
                precise float3 delta=emitted-emission;
                delta=weight*delta;
                emission=delta+emission;
            }
        }
    }
    if((params.height2_words.x|params.height2_words.y)!=0u){
        float width=f16tof32((params.height2_coefficients.w<<4u)&32752u);
        float power=f16tof32((params.height2_coefficients.w>>7u)&32752u);
        float curve=iw24_height_curve(height_texel.g,params.native_height_reference_thresholds.z,width,power,
            (params.height2_words.y&2u)!=0u,(params.height2_words.x&1073741824u)!=0u);
        float colour_weight=(params.height2_words.y&4u)!=0u?s.color.g:1.0;
        precise float weight=curve*colour_weight;
        // Ordered >= preserves the native unordered-less rejection, including NaN.
        if(weight>=asfloat(0x3b808081u)){
            float2 uv2=iw24_static_layer_uv(s.uv,params.surface2_words,params.surface2_uv_control);
            float4 angular2=0.0;
            if((params.surface2_words.x&63488u)!=0u)angular2=sample_native_surface2_angular_mask(uv2);
            iw24_LayerPrimaryFields layer2=iw24_unpack_layer_primary(sample_surface2_color(uv2),
                sample_surface2_normal(uv2),params.surface2_words,params.native_surface2_coefficients,
                params.native_surface2_tint_words,angular2);
            fields=iw24_fold_layer_primary(fields,layer2,params.surface2_words,weight);
            if((params.surface2_words.x&64u)!=0u){
                precise float3 coefficients=params.native_height_reference_emission_gain*params.surface2_emission_coefficients;
                precise float3 emitted=coefficients*sample_surface2_emission(uv2).rgb;
                precise float3 delta=emitted-emission;
                delta=weight*delta;
                emission=delta+emission;
            }
        }
    }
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
