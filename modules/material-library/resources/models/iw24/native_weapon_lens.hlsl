// Each complete a313/3935/529/da21 source qualifies its own frame component and inputs.
typedef iw24_WeaponLensAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float3 iw24_weapon_lens_background(Surface s,PackedLitAttributes a){
    float nv=saturate(dot(normalize(a.surface.normal),s.view_dir));
    float3 beer=iw24_weapon_optical_view_beer(a.surface,nv);
    return iw24_weapon_lens_destination(beer,iw24_weapon_optical_energy(a.surface,a.film,nv),a.surface.opacity,a.frame_weight);
}
float3 iw24_weapon_lens_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 f0=iw24_077_f0(a.surface),cd=iw24_077_diffuse(a.surface),response=0.0;
    if(nl>0.0){
        response=iw24_weapon_optical_front_response(a.surface,a.film,n,v,l,raw_nl,f0,cd);
    }
    if(back_nl>0.0){
        response=response+iw24_primary_absorption_back(n,v,l,a.surface.smoothness,f0.g,
            a.surface.native_scatter_colour,a.surface.absorption,a.surface.thickness,
            iw24_weapon_optical_energy(a.surface,a.film,back_nl));
    }
    return response*a.surface.opacity/PI;
}
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.surface.opacity;}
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
    float3 n=normalize(a.surface.normal),v=s.view_dir,lit=0.0;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_weapon_lens_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Native scene/SH/cb3[7] consumers remain outside this local workbench response.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a.surface)*a.surface.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a.surface))*iw24_077_f0(a.surface))
            *frame.environment.y*a.surface.opacity;
    }
    lit=a.frame_weight*lit;
    return scene?lit+iw24_weapon_lens_background(s,a)*scene_sample(scene_uv(s.world_position)):lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
