/** @brief PS0251 与 D280 分别使用各自原输入，按原 C0 启用吸收及对应背向响应。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=(PackedLitAttributes)0;
    bool absorption_enabled=params.native_optical_absorption_disabled==0u&&(params.surface0_words.x&1024u)!=0u;
    a.surface=iw24_evaluate_ga_optical_inputs(s,absorption_enabled);
    uint4 layer_words=params.native_secondary_colour_words;
    float weight=s.color.r;
    if(layer_words.x!=0u&&(params.native_optical_controls.x&128u)!=0u){
        weight=weight*sample_surface_mask(s.uv).r;
    }
    if(layer_words.x!=0u&&weight>=asfloat(0x3b808081u)){
        float2 uv=iw24_height3ceb_layer_uv(s.uv_layers[1],layer_words,params.native_secondary_colour_uv,
            params.preview_material_time_seconds);
        iw24_LayerPrimaryFields layer=iw24_unpack_optional_layer_primary(sample_layer_color(uv),0.0,
            layer_words,params.native_secondary_colour_coefficients,params.native_secondary_colour_tint,0.0);
        iw24_LayerPrimaryFields base=(iw24_LayerPrimaryFields)0;
        base.colour=a.surface.albedo;
        base.reflectance=a.surface.reflectance;
        base=iw24_fold_layer_colour0_primary(base,layer,layer_words,weight);
        a.surface.albedo=base.colour;
        a.surface.reflectance=base.reflectance;
    }
    float2 opacity_uv=iw24_distorted_prepass_uv(s.uv,params.surface0_words);
    a.surface.opacity=sample_opacity(opacity_uv).r*s.color.a;
    a.surface.output_opacity=iw24_output_opacity(s,a);
    float3x3 frame=mat_tangent_frame(s);
    float3 tangent=float3(frame[0][0],frame[1][0],frame[2][0]);
    float3 bitangent=float3(frame[0][1],frame[1][1],frame[2][1]);
    iw24_dual_anisotropic_inputs(a,sample_native_anisotropy_map(s.uv),
        params.native_anisotropy_words,params.native_anisotropy_colour_words,tangent,bitangent);
    return a;
}
