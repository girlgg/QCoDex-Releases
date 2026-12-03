// Own PSf65c static base and normal4 first layer; all raw words and original images are provider-qualified.
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    // Own R0 bit10 is clear: the native zero transmission phi produces absorption127, without an R34 read.
    iw24_HeightOpticalFields optical=iw24_unpack_height_optical(0.0,angular,params.surface0_words,
        params.native_angular_words,params.native_absorption_film_optical0,true);
    float film=iw24_thin_film_scalar(angular.b,params.surface0_words,params.native_absorption_film_optical0);
    float weight=s.color.r;
    if(!isnan(weight)&&weight>=asfloat(0x3b808081u)){
        float2 uv1=iw24_static_layer_uv(s.uv,params.surface1_words,params.surface1_uv_control);
        float4 angular1=sample_native_surface1_angular_mask(uv1);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(0.0,sample_surface1_normal(uv1),
            params.surface1_words,params.native_surface1_coefficients,params.native_surface1_tint_words,angular1);
        iw24_HeightOpticalFields layer_optical=iw24_unpack_height_optical(sample_surface1_absorption(uv1).rgb,
            angular1,params.surface1_words,params.native_surface1_coefficients,params.native_absorption_film_optical1,true);
        float layer_film=iw24_thin_film_scalar(angular1.b,params.surface1_words,params.native_absorption_film_optical1);
        fields=iw24_fold_layer_colour0_primary(fields,layer,params.surface1_words,weight);
        fields=iw24_fold_layer_normal4_primary(fields,layer,params.surface1_words,weight);
        optical=iw24_fold_height_optical(optical,layer_optical,params.surface1_words,weight);
        film=iw24_fold_thin_film(film,layer_film,params.surface1_words,weight);
    }
    precise float squared=dot(fields.normal_xy,fields.normal_xy);
    precise float z=1.0-0.6*squared;
    float3 local=normalize(float3(fields.normal_xy,z));
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.surface.albedo=fields.colour;a.surface.reflectance=fields.reflectance;
    a.surface.smoothness=saturate(fields.smoothness);a.surface.normal=mat_apply_normal(s,local,1.0);
    a.surface.opacity=1.0;a.surface.emission=0.0;
    a.surface.native_occlusion=fields.occlusion;a.surface.native_angular_gain=fields.angular_gain;
    a.surface.absorption=min(optical.absorption,127.0);a.surface.thickness=optical.thickness;
    a.surface.native_scatter_colour=optical.scatter_colour;
    a.film=film;a.surface.output_opacity=iw24_output_opacity(s,a);
    return a;
}
