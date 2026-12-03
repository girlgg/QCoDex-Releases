PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_packed_basic_inputs(s,true,params.native_angular_words);
    float2 uv=iw24_base_uv(s.uv,params.surface0_words);
    a.native_occlusion=(params.surface0_words.x&32u)!=0u?sample_native_occlusion(uv).b:1.0;
    float4 mask=0.0;
    if((params.surface0_words.x&63488u)!=0u)mask=sample_native_angular_mask(uv);
    bool colour_mask=(params.surface0_words.x&2097152u)!=0u;
    a.native_angular_gain=0.0;
    if((params.surface0_words.x&16384u)!=0u){
        precise float angular_mask=mask.r*asfloat(0x3b808081u);
        if(colour_mask)angular_mask=asfloat(0x3b808081u);
        a.native_angular_gain=angular_mask*float(params.native_angular_words.z>>24u);
    }
    a.native_scatter_colour=0.0;
    if((params.surface0_words.x&8192u)!=0u){
        precise float gain=float((params.native_angular_words.z>>16u)&255u)*asfloat(0x3c008081u);
        a.native_scatter_colour=gain*(colour_mask?mask.rgb:mask.ggg);
    }
    a.native_scatter_thickness=asfloat(0x3b808081u);
    if((params.surface0_words.x&2048u)!=0u){
        float thickness=f16tof32((params.native_absorption_words.z<<4u)&32752u);
        a.native_scatter_thickness=max(thickness*mask.a,asfloat(0x3b808081u));
    }
    float3 cd=iw24_077_diffuse(a);
    if((params.native_scatter_controls.x&64u)!=0u){
        float maximum=max(cd.r,max(cd.g,cd.b));
        float inverse=maximum>0.0?asfloat(2129859010-asint(maximum)):0.0;
        precise float3 modulated=cd*a.native_scatter_colour;
        a.native_scatter_colour=modulated*inverse;
    }
    a.native_dual_roughness=float(params.native_scatter_dual_roughness);
    a.native_secondary_smoothness=a.smoothness;
    if(params.native_scatter_dual_roughness!=0u){
        a.native_secondary_smoothness=saturate(a.smoothness*asfloat(0x3fbae148u));
        a.smoothness=a.smoothness*asfloat(0x3f4ccccdu);
    }
    return a;
}
