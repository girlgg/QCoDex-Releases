// Independently qualified FF24 PSc445/VS5a30 front/back local response.
// Scene overrides, iridescence/coat, lamp cap/width and native SH remain partial.
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.opacity*a.opacity;}
float iw24_absorption_energy(PackedLitAttributes a,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,a.smoothness)*0.984375+0.0078125,0.0);
    return iw24_primary_diffuse_energy(iw24_077_f0(a),lookup.b,lookup.a);
}
float3 iw24_absorption_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float nv=saturate(dot(n,v));
    float3 f0=iw24_077_f0(a),cd=iw24_077_diffuse(a),response=0.0;
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),vh=dot(v,h);
        float dv;
        if(a.native_dual_roughness>0.5){
            float secondary=max(1.0-a.native_secondary_smoothness,asfloat(0x3c23d70au));
            dv=iw24_primary_dual_dv(iw24_077_roughness(a),secondary,nh*nh,nv,abs(raw_nl));
        }else{
            dv=iw24_primary_dv(iw24_077_roughness(a),nh*nh,nv,abs(raw_nl));
        }
        response=iw24_primary_front_response(cd,f0,dv,raw_nl,vh,iw24_absorption_energy(a,raw_nl),
            a.native_occlusion,a.native_angular_gain);
    }
    if(back_nl>0.0){
        response=response+iw24_primary_absorption_back(n,v,l,a.smoothness,f0.g,
            a.native_scatter_colour,a.absorption,a.thickness,iw24_absorption_energy(a,back_nl));
    }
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
        lit+=iw24_absorption_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Existing preview environment: not the game's SH or view-LUT pipeline.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
