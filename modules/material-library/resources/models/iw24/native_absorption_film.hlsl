// Own PSf65c opaque single-DV/Beer/film response. Provider retains the original source34 sampling gate.
typedef iw24_ThinFilmAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.surface.opacity*a.surface.opacity;}
float iw24_absorption_film_energy(PackedLitAttributes a,float3 f0,float cosine){
    float2 uv=float2(cosine,a.surface.smoothness)*0.984375+0.0078125;
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,uv,0.0);
    precise float3 energy=lookup.b*f0+lookup.a;
    if(a.film>0.0){
        float3 sampled=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,float2(a.film,cosine),0.0).rgb;
        energy=iw24_thin_film_lookup(energy,f0,sampled);
    }
    return 1.0-max(energy.r,max(energy.g,energy.b));
}
float3 iw24_absorption_film_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float nv=saturate(dot(n,v));
    float3 f0=iw24_077_f0(a.surface),cd=iw24_077_diffuse(a.surface),response=0.0;
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),raw_vh=dot(v,h),absolute_vh=abs(raw_vh);
        float dv=iw24_primary_dv(iw24_077_roughness(a.surface),nh*nh,nv,abs(raw_nl));
        float power=iw24_primary_pow5(1.0-absolute_vh);
        precise float3 fresnel=power*(1.0-f0)+f0;
        if(a.film>0.0){
            float3 sampled=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,
                float2(a.film,absolute_vh),0.0).rgb;
            fresnel=iw24_thin_film_lookup(fresnel,f0,sampled);
        }
        response=iw24_primary_front_response_fresnel_diffuse(cd,fresnel,dv,raw_nl,raw_vh,
            iw24_absorption_film_energy(a,f0,raw_nl),a.surface.native_occlusion,a.surface.native_angular_gain,1.0);
    }
    if(back_nl>0.0){
        response=response+iw24_primary_absorption_back(n,v,l,a.surface.smoothness,f0.g,
            a.surface.native_scatter_colour,a.surface.absorption,a.surface.thickness,
            iw24_absorption_film_energy(a,f0,back_nl));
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
        lit+=iw24_absorption_film_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Workbench environment is separate from the native SH / view-LUT routes.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a.surface)*a.surface.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a.surface))*iw24_077_f0(a.surface))*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
