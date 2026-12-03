// Independently qualified FF24 PS309/VS127 and PSd4fa/VS1a4 local premultiplied responses.
// C4 luminance gain belongs to its later scene/exposure phase, not this primary response.
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){
    precise float square=a.opacity*a.opacity;
    precise float destination=1.0-square;
    precise float average=dot(destination.xxx,asfloat(0x3eaaaaabu).xxx);
    return 1.0-average;
}
float3 iw24_premultiplied_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l);
    if(saturate(raw_nl)<=0.0)return 0.0;
    float3 h=normalize(v+l);
    float nh=dot(n,h),nv=saturate(dot(n,v)),raw_vh=dot(v,h);
    float dv;
    // The authored wrappers publish a fixed lobe capability, never an editable selector.
    if(a.native_dual_roughness>0.5){
        float rb=max(1.0-a.native_secondary_smoothness,asfloat(0x3c23d70au));
        dv=iw24_primary_dual_dv(iw24_077_roughness(a),rb,nh*nh,nv,abs(raw_nl));
    }else{
        dv=iw24_primary_dv(iw24_077_roughness(a),nh*nh,nv,abs(raw_nl));
    }
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(raw_nl,a.smoothness)*0.984375+0.0078125,0.0);
    float3 f0=iw24_077_f0(a),cd=iw24_077_diffuse(a);
    float energy=iw24_primary_diffuse_energy(f0,lookup.b,lookup.a);
    float3 response=iw24_primary_front_response(cd,f0,dv,raw_nl,raw_vh,energy,
        a.native_occlusion,a.native_angular_gain);
    // Native direct accumulators multiply the actual coverage here; C4 gain is separate.
    return response*a.opacity/PI;
}
float engine_opacity(PackedLitAttributes a){return a.output_opacity;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.albedo*a.opacity;
    if(mode==2.0)return (normalize(a.normal)*0.5+0.5)*a.opacity;
    if(mode==3.0)return iw24_077_roughness(a).xxx*a.opacity;
    if(mode==4.0)return iw24_077_f0(a)*a.opacity;
    if(mode==5.0)return a.native_occlusion.xxx*a.opacity;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 n=normalize(a.normal),v=s.view_dir,lit=a.emission*a.opacity;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_premultiplied_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Existing workbench environment is its own policy, not the source SH/scene stage.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))
            *frame.environment.y*a.opacity;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
