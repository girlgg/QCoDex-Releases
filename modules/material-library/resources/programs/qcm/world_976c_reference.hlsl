/** @brief 976C 自身单层文件光学输入；不读取原生时钟、当前 instance 或额外流默认。 */
PackedLitAttributes evaluate_material(Surface s){
    float2 uv=iw24_static_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control);
    float4 angular=sample_native_angular_mask(uv);
    iw24_LayerPrimaryFields fields=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,angular);
    PackedLitAttributes a=iw24_layer_primary_surface(s,fields,1.0);
    iw24_HeightOpticalFields optical=iw24_unpack_height_optical(sample_absorption(uv).rgb,
        angular,params.surface0_words,params.native_angular_words,params.native_absorption_words,true);
    a.opacity=s.color.a;
    a.absorption=min(optical.absorption,127.0);a.thickness=optical.thickness;
    a.native_scatter_colour=optical.scatter_colour;
    if((params.native_world_controls.x&64u)!=0u){
        float3 cd=iw24_077_diffuse(a);
        float maximum=max(cd.r,max(cd.g,cd.b));
        float inverse=maximum>0.0?asfloat(2129859010-asint(maximum)):0.0;
        precise float3 product=cd*a.native_scatter_colour;
        a.native_scatter_colour=product*inverse;
    }
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
