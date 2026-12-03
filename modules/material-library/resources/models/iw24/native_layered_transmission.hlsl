// Independently qualified DDBD / C629 layered optical response.
// Source34 remains unavailable until its original s2/SRV contract is supplied.
typedef iw24_ThinFilmAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_transmission_square(PackedLitAttributes a){return saturate(a.surface.thickness*a.surface.thickness);}
float iw24_layered_transmission_energy(PackedLitAttributes a,float light_normal){
    float2 uv=float2(light_normal,a.surface.smoothness)*0.984375+0.0078125;
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,uv,0.0);
    float3 f0=iw24_077_f0(a.surface);
    float3 energy=iw24_transmission_energy(lookup,f0,iw24_transmission_square(a));
    if(a.film>0.0){
        float3 sampled=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,float2(a.film,light_normal),0.0).rgb;
        energy=iw24_thin_film_lookup(energy,f0,sampled);
    }
    return 1.0-max(energy.r,max(energy.g,energy.b));
}
// Own ordinary local MRT1 is (1,1,1,0): ONE/INV_SRC1_COLOR has zero destination.
// The view Beer coefficient instead weights native source1/t1 RGB inside MRT0.
// Native scene sampling and DDBD's frame-selected MRT1 rewrite are not supplied.
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.surface.opacity;}
float3 iw24_layered_transmission_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 f0=iw24_077_f0(a.surface),cd=iw24_077_diffuse(a.surface),response=0.0;
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),nv=saturate(dot(n,v)),raw_vh=dot(v,h);
        float dv=iw24_primary_dv(iw24_077_roughness(a.surface),nh*nh,nv,abs(raw_nl));
        float power=iw24_primary_thickness_power(1.0-abs(raw_vh),iw24_transmission_square(a));
        precise float3 fresnel=power*(1.0-f0)+f0;
        if(a.film>0.0){
            float3 sampled=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,float2(a.film,abs(raw_vh)),0.0).rgb;
            fresnel=iw24_thin_film_lookup(fresnel,f0,sampled);
        }
        float3 reflected_view=reflect(-v,n);
        float multiplier=iw24_transmission_diffuse_multiplier(reflected_view,-n,l,
            a.surface.native_additional_diffuse_gain);
        response=iw24_primary_front_response_fresnel_diffuse(cd,fresnel,dv,raw_nl,raw_vh,
            iw24_layered_transmission_energy(a,raw_nl),a.surface.native_occlusion,
            a.surface.native_angular_gain,multiplier);
    }
    if(back_nl>0.0){
        response=response+iw24_primary_absorption_back(n,v,l,a.surface.smoothness,f0.g,
            a.surface.native_scatter_colour,a.surface.absorption,a.surface.thickness,
            iw24_layered_transmission_energy(a,back_nl));
    }
    return response*a.surface.opacity/PI;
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
    float3 n=normalize(a.surface.normal),v=s.view_dir,lit=a.surface.emission*a.surface.opacity;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_layered_transmission_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Explicit workbench environment; native SH/SSR/refraction remain unavailable.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a.surface)*a.surface.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a.surface))*iw24_077_f0(a.surface))
            *frame.environment.y*a.surface.opacity;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
