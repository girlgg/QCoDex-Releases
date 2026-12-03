// Own PSd886 source-local surface and anisotropic primary response.
// Scene overrides, iridescence/coat, lamp cap/width and native SH remain partial.
typedef iw24_AnisotropicAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.surface.opacity*a.surface.opacity;}
float3 iw24_anisotropic_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl);
    if(nl<=0.0)return 0.0;
    float3 half_vector=normalize(v+l);
    float nh=dot(n,half_vector),nv=saturate(dot(n,v)),raw_vh=dot(v,half_vector);
    float3 f0=iw24_077_f0(a.surface),cd=iw24_077_diffuse(a.surface);
    float dv=iw24_anisotropic_dv(a.surface.smoothness,nh*nh,dot(a.direction,half_vector),nv,abs(raw_nl),a.anisotropy);
    float2 uv=float2(raw_nl,a.surface.smoothness)*0.984375+0.0078125;
    // Numerical data remains active when material texture display is disabled.
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,uv,0.0);
    float energy=iw24_primary_diffuse_energy(f0,lookup.b,lookup.a);
    precise float3 response;
    if(a.surface.native_additional_diffuse_gain>0.0){
        response=iw24_primary_front_response_additional(cd,f0,dv,raw_nl,raw_vh,energy,
            a.surface.native_occlusion,a.surface.native_angular_gain,nh,a.surface.native_additional_diffuse_gain);
    }else{
        response=iw24_primary_front_response(cd,f0,dv,raw_nl,raw_vh,energy,
            a.surface.native_occlusion,a.surface.native_angular_gain);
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
        lit+=iw24_anisotropic_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Existing preview environment: not the game's SH or view-LUT pipeline.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a.surface)*a.surface.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a.surface))*iw24_077_f0(a.surface))*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
