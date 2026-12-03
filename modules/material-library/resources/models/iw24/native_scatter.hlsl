// Independently recovered FF24 PS305 and reference-pose PSd11 local lighting.
// Native scene lamp cap/width, SH and dynamic material replacements remain separate.
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.opacity*a.opacity;}
float3 iw24_scatter_back_weight(PackedLitAttributes a){
    float3 cd=iw24_077_diffuse(a);
    precise float3 delta=cd+asfloat(0xbea8f5c3u);
    precise float3 squared=delta*delta;
    precise float3 fourth=squared*squared;
    precise float3 sigma=fourth*100.0;
    sigma=sigma+3.5;
    sigma=sigma/max(a.native_scatter_colour,asfloat(0x387fda40u));
    precise float narrow=a.native_scatter_thickness*asfloat(0xbfb8aa3bu);
    precise float broad=a.native_scatter_thickness*asfloat(0xbef6384fu);
    precise float3 weight=exp2(narrow*sigma)*0.25;
    return weight+exp2(broad*sigma)*0.75;
}
float iw24_scatter_dv(PackedLitAttributes a,float nh_squared,float nv,float nl_absolute){
    if(a.native_dual_roughness<0.5){
        return iw24_primary_dv(iw24_077_roughness(a),nh_squared,nv,nl_absolute);
    }
    float rb=max(1.0-a.native_secondary_smoothness,asfloat(0x3c23d70au));
    return iw24_primary_dual_dv(iw24_077_roughness(a),rb,nh_squared,nv,nl_absolute);
}
float iw24_scatter_diffuse_energy(PackedLitAttributes a,float light_normal){
    float2 uv=float2(light_normal,a.smoothness)*0.984375+0.0078125;
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,uv,0.0);
    return iw24_primary_diffuse_energy(iw24_077_f0(a),lookup.b,lookup.a);
}
float3 iw24_scatter_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 cd=iw24_077_diffuse(a),response=0.0;
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),nv=saturate(dot(n,v)),raw_vh=dot(v,h);
        float3 f0=iw24_077_f0(a);
        float energy=iw24_scatter_diffuse_energy(a,raw_nl);
        float dv=iw24_scatter_dv(a,nh*nh,nv,abs(raw_nl));
        response=iw24_primary_front_response(cd,f0,dv,raw_nl,raw_vh,energy,
            a.native_occlusion,a.native_angular_gain);
    }
    if(back_nl>0.0){
        // d11 SSA8787 is FMin(1, qNaN), which DXIL defines as the non-NaN operand1.
        // This is a literal shader expression, not a default for a missing frame input.
        float back_energy=iw24_scatter_diffuse_energy(a,back_nl);
        precise float back_weight=back_nl*back_energy;
        response=response+cd*(back_weight*iw24_scatter_back_weight(a));
    }
    // The qualified opaque base scalar is literal-one coverage. C4 luminance
    // control belongs to a separate native frame branch, not this local response.
    return response/PI;
}
float engine_opacity(PackedLitAttributes a){return a.opacity;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.albedo;
    if(mode==2.0)return normalize(a.normal)*0.5+0.5;
    if(mode==3.0)return iw24_077_roughness(a).xxx;
    if(mode==4.0)return iw24_077_f0(a);
    if(mode==5.0)return a.native_occlusion.xxx;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 n=normalize(a.normal),v=s.view_dir,lit=a.emission;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_scatter_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Existing workbench environment remains independent of the game's SH stage.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
