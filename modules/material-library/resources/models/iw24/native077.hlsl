// Qualified FF24 PS077/VS445 local surface and primary-light core.
// Scene overrides, iridescence/coat, lamp cap/width and native SH remain partial.
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.opacity*a.opacity;}
float3 iw24_077_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl);
    if(nl<=0.0)return 0.0;
    float3 half_vector=normalize(v+l);
    float nh=dot(n,half_vector),nv=saturate(dot(n,v)),raw_vh=dot(v,half_vector);
    float3 f0=iw24_077_f0(a),cd=iw24_077_diffuse(a);
    float roughness=iw24_077_roughness(a);
    float dv;
    if(a.native_dual_roughness>0.5){
        float secondary=max(1.0-a.native_secondary_smoothness,asfloat(0x3c23d70au));
        dv=iw24_primary_dual_dv(roughness,secondary,nh*nh,nv,abs(raw_nl));
    }else{
        dv=iw24_primary_dv(roughness,nh*nh,nv,abs(raw_nl));
    }
    float2 uv=float2(raw_nl,a.smoothness)*0.984375+0.0078125;
    // Numerical data remains active when material texture display is disabled.
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,uv,0.0);
    float energy=iw24_primary_diffuse_energy(f0,lookup.b,lookup.a);
    precise float3 response;
    if(a.native_additional_diffuse_gain>0.0){
        response=iw24_primary_front_response_additional(cd,f0,dv,raw_nl,raw_vh,energy,
            a.native_occlusion,a.native_angular_gain,nh,a.native_additional_diffuse_gain);
    }else{
        response=iw24_primary_front_response(cd,f0,dv,raw_nl,raw_vh,energy,
            a.native_occlusion,a.native_angular_gain);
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
        lit+=iw24_077_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    const uint local_count = scene_map_spot_light_count();
    for (uint i = 0u; i < local_count; ++i) {
        const MapSpotLightGpu light = map_spot_lights[i];
        float3 direction;
        float attenuation, projected_cosine;
        scene_map_spot_light_sample(light, s.world_position, n, direction, attenuation, projected_cosine);
        if (attenuation > 0.0) {
            if (projected_cosine >= 0.0) {
                const float incidence = saturate(dot(n, direction));
                attenuation *= incidence > 0.0 ? projected_cosine / incidence : 0.0;
            }
            lit += iw24_077_brdf(a, n, v, direction) * light.radiance_cone_offset.xyz * attenuation;
        }
    }
    // Existing preview environment: not the game's SH or view-LUT pipeline.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))*frame.environment.y;
    }
    lit += scene_surface_lightmap_irradiance(s.baked_sample, s.lightmap_uv, n, s.world_normal, s.world_tangent) *
        iw24_077_diffuse(a);
    lit += scene_baked_irradiance(s.baked_sample, s.world_position, n) * iw24_077_diffuse(a) * a.native_occlusion;
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
