// Own77c source/profile and real cb255.x remain mandatory provider gates.
typedef iw24_WeaponTwoSurfaceAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return min(iw24_weapon_two_opacity(s,a),32255.0);}
float engine_opacity(PackedLitAttributes a){return a.output_opacity;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.surface0.albedo;
    if(mode==2.0)return normalize(a.surface0.normal)*0.5+0.5;
    if(mode==3.0)return iw24_077_roughness(a.surface0).xxx;
    if(mode==4.0)return iw24_077_f0(a.surface0);
    if(mode==5.0)return a.surface0.native_occlusion.xxx;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 diffuse=0.0,specular=0.0;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        iw24_WeaponTwoLightComponents response=iw24_weapon_two_components(a,s.view_dir,l);
        diffuse+=response.diffuse*lights[i].radiance.xyz*attenuation;
        specular+=response.specular*lights[i].radiance.xyz*attenuation;
    }
    // Explicit workbench environment; native SH/refraction/frame services are separate.
    if(frame.environment.y>0.0){
        float3 n1=normalize(a.surface1.normal),n0=normalize(a.surface0.normal);
        float nv1=saturate(dot(n1,s.view_dir));
        precise float3 transmission=iw24_weapon_two_view_step(iw24_weapon_optical_view_beer(a.surface1,nv1),
            iw24_weapon_optical_energy(a.surface1,a.film1,nv1),a.surface1.opacity,float3(1,1,1));
        precise float3 square=transmission*transmission;
        float3 diffuse1=sh_irradiance(n1)*iw24_077_diffuse(a.surface1)*a.surface1.native_occlusion;
        float3 diffuse0=sh_irradiance(n0)*iw24_077_diffuse(a.surface0)*a.surface0.native_occlusion;
        float3 specular1=scene_specular_environment(reflect(-s.view_dir,n1),iw24_077_roughness(a.surface1))*iw24_077_f0(a.surface1);
        float3 specular0=scene_specular_environment(reflect(-s.view_dir,n0),iw24_077_roughness(a.surface0))*iw24_077_f0(a.surface0);
        diffuse+=(diffuse1*a.surface1.opacity+diffuse0*a.surface0.opacity*square)*frame.environment.y;
        specular+=(specular1*a.surface1.opacity+specular0*a.surface0.opacity*square)*frame.environment.y;
    }
    precise float3 weighted_diffuse=a.frame_weight*diffuse;
    precise float3 weighted_specular=a.frame_weight*specular;
    return min(weighted_diffuse+weighted_specular,32255.0);
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
