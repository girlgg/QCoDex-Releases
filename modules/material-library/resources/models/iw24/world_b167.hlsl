/** @brief B167 文件局部固定模型；保留 diffuse/spec 两路及自身 sqrt(Cd) 末端顺序。 */
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
struct WorldB167Components {
    float3 diffuse;
    float3 specular;
};
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.opacity;}
float world_b167_energy(PackedLitAttributes a,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,a.smoothness)*0.984375+0.0078125,0.0);
    return iw24_primary_diffuse_energy(iw24_077_f0(a),lookup.b,lookup.a);
}
WorldB167Components world_b167_components(PackedLitAttributes a,float3 n,float3 v,float3 l){
    WorldB167Components result=(WorldB167Components)0;
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 f0=iw24_077_f0(a);
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),nv=saturate(dot(n,v)),vh=dot(v,h);
        float dv=iw24_primary_dv(iw24_077_roughness(a),nh*nh,nv,abs(raw_nl));
        float power=iw24_primary_pow5(1.0-abs(vh));
        precise float3 fresnel=power*(1.0-f0)+f0;
        iw24_PrimaryFrontComponents terms=iw24_primary_front_components(float3(1,1,1),
            fresnel,dv,raw_nl,vh,world_b167_energy(a,raw_nl),
            a.native_occlusion,0.0,1.0);
        result.diffuse=terms.diffuse*terms.horizon;
        result.specular=terms.specular*terms.horizon;
    }
    if(back_nl>0.0){
        result.specular=result.specular+iw24_primary_absorption_back(n,v,l,a.smoothness,f0.g,
            a.native_scatter_colour,a.absorption,a.thickness,world_b167_energy(a,back_nl));
    }
    return result;
}
/** @brief 原9070/9073/9126的普通输出：两次乘同一 sqrt，不把 Cd 提前合入方向响应。 */
float3 world_b167_diffuse_product(float3 cd,float3 accumulated){
    float3 root=sqrt(cd);
    precise float3 first=root*accumulated;
    precise float3 result=first*root;
    return result;
}
float3 world_b167_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    WorldB167Components terms=world_b167_components(a,n,v,l);
    return (terms.specular+world_b167_diffuse_product(iw24_077_diffuse(a),terms.diffuse))/PI;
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
    float3 n=normalize(a.normal),v=s.view_dir,specular=a.emission,diffuse=0.0;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        WorldB167Components terms=world_b167_components(a,n,v,l);
        specular+=(terms.specular/PI)*lights[i].radiance.xyz*attenuation;
        diffuse+=(terms.diffuse/PI)*lights[i].radiance.xyz*attenuation;
    }
    float3 lit=specular+world_b167_diffuse_product(iw24_077_diffuse(a),diffuse);
    // 此处为已有独立工作台环境；不恢复原生 SH、sensor 或 cb3[18/19/22]。
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
