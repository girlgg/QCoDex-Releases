// Retain native encoded reflectance; lighting and roughness floor follow preview policy.
struct PackedLitAttributes {
    float3 albedo; float reflectance; float smoothness; float3 normal;
    float opacity; float3 absorption; float thickness; float transmission_enabled;
    float premultiplied_coverage; float output_opacity; float3 emission;
};
typedef PackedLitAttributes MaterialAttributes;
float iw24_metal(PackedLitAttributes a){return saturate(a.reflectance-0.1)/0.9;}
float3 iw24_f0(PackedLitAttributes a){return saturate(iw24_metal(a)*a.albedo+min(a.reflectance,0.1));}
float iw24_roughness(PackedLitAttributes a){return max(1.0-saturate(a.smoothness),0.03);}
float engine_opacity(PackedLitAttributes a){return a.premultiplied_coverage>0.5?a.output_opacity:a.opacity;}
float3 iw24_transmitted_energy(Surface s,PackedLitAttributes a){
    float ndv=saturate(dot(normalize(a.normal),s.view_dir));
    float3 transmission=select(a.absorption<127.0,saturate(exp(-a.absorption*a.thickness/max(ndv,0.001))),float3(0,0,0));
    float3 f0=iw24_f0(a),fresnel=f0+(1.0-f0)*pow(1.0-ndv,5.0);
    return transmission*(1.0-max(fresnel.x,max(fresnel.y,fresnel.z)));
}
float iw24_output_opacity(Surface s,PackedLitAttributes a){
    float3 energy=0.0;if(a.transmission_enabled>0.5)energy=iw24_transmitted_energy(s,a);
    float3 destination=1.0-a.opacity*a.opacity*(1.0-energy);return 1.0-dot(destination,float3(0.3333333432674408,0.3333333432674408,0.3333333432674408));
}
float3 iw24_premultiply(float3 rgb,PackedLitAttributes a){return rgb*(a.premultiplied_coverage>0.5?a.opacity:1.0);}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return iw24_premultiply(a.albedo,a);
    if(mode==2.0)return iw24_premultiply(normalize(a.normal)*0.5+0.5,a);
    if(mode==3.0)return iw24_premultiply(iw24_roughness(a).xxx,a);
    if(mode==4.0)return iw24_premultiply(iw24_f0(a),a);
    if(mode==5.0)return iw24_premultiply(float3(1,1,1),a);return 0.0;
}
float3 iw24_brdf(float3 n,float3 v,float3 l,float3 diffuse,float roughness,float3 f0){
    float ndl=max(dot(n,l),0.0),ndv=max(dot(n,v),0.0001);if(ndl<=0.0)return 0.0;
    float3 h=normalize(v+l);float ndh=max(dot(n,h),0.0),vdh=max(dot(v,h),0.0);
    float alpha=roughness*roughness,a2=alpha*alpha;
    float d=a2/(PI*pow(ndh*ndh*(a2-1.0)+1.0,2.0)),k=pow(roughness+1.0,2.0)/8.0;
    float g=(ndl/(ndl*(1.0-k)+k))*(ndv/(ndv*(1.0-k)+k));float3 f=f0+(1.0-f0)*pow(1.0-vdh,5.0);
    return ((1.0-f)*diffuse/PI+d*g*f/max(4.0*ndl*ndv,0.0001))*ndl;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 n=normalize(a.normal),v=s.view_dir,diffuse=saturate((1.0-iw24_metal(a))*a.albedo),f0=iw24_f0(a);
    float roughness=iw24_roughness(a);float3 lit=a.emission;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_brdf(n,v,l,diffuse,roughness,f0)*lights[i].radiance.xyz*attenuation;
    }
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n),env_specular=scene_specular_environment(reflection,roughness);
        lit+=(sh_irradiance(n)*diffuse+env_specular*f0)*frame.environment.y;
    }
    if(scene&&a.transmission_enabled>0.5){float3 energy=iw24_transmitted_energy(s,a);float coverage=saturate(a.opacity);float3 destination=1.0-coverage*coverage*(1.0-energy);return lit*coverage+destination*scene_sample(scene_uv(s.world_position));}
    return iw24_premultiply(lit,a);
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
