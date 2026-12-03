// Dual-direction anisotropic front response and the source-enabled BA-energy Beer back response.
typedef iw24_DualAnisotropicAbsorptionAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.surface.opacity*a.surface.opacity;}
float iw24_dual_anisotropic_energy(PackedLitAttributes a,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,a.surface.smoothness)*0.984375+0.0078125,0.0);
    return iw24_primary_diffuse_energy(iw24_077_f0(a.surface),lookup.b,lookup.a);
}
float3 iw24_dual_anisotropic_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 f0=iw24_077_f0(a.surface),cd=iw24_077_diffuse(a.surface),response=0.0;
    if(nl>0.0){
        float3 half_vector=normalize(v+l);
        float nh=dot(n,half_vector),nv=saturate(dot(n,v)),raw_vh=dot(v,half_vector);
        float3 dv=iw24_dual_anisotropic_dv(a,nh*nh,half_vector,nv,abs(raw_nl));
        float power=iw24_primary_pow5(1.0-abs(raw_vh));
        precise float3 fresnel=power*(1.0-f0)+f0;
        response=iw24_primary_front_response_rgb_dv(cd,fresnel,dv,raw_nl,raw_vh,
            iw24_dual_anisotropic_energy(a,raw_nl),a.surface.native_occlusion,
            a.surface.native_angular_gain);
    }
    if(back_nl>0.0&&a.surface.transmission_enabled>0.0){
        response=response+iw24_primary_absorption_back(n,v,l,a.surface.smoothness,f0.g,
            a.surface.native_scatter_colour,a.surface.absorption,a.surface.thickness,
            iw24_dual_anisotropic_energy(a,back_nl));
    }
    return response/PI;
}
float engine_opacity(PackedLitAttributes a){return a.surface.opacity;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.surface.albedo;
    if(mode==2.0)return normalize(a.surface.normal)*0.5+0.5;
    if(mode==3.0)return iw24_077_roughness(a.surface).xxx;
    if(mode==4.0)return iw24_077_f0(a.surface);
    if(mode==5.0)return a.surface.native_occlusion.xxx;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 n=normalize(a.surface.normal),v=s.view_dir,lit=a.surface.emission;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_dual_anisotropic_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Workbench environment is separate from native SH/frame/thermal output.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a.surface)*a.surface.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a.surface))*iw24_077_f0(a.surface))*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
