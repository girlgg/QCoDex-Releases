/** @brief 976C 自身文件局部 RGB 光学响应；正向权重与镜面 / Beer 背向分别累积。 */
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
struct World976CComponents {
    float3 diffuse_weight;
    float3 specular;
};
float world_976c_energy(PackedLitAttributes a,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,a.smoothness)*0.984375+0.0078125,0.0);
    float3 reflected=iw24_primary_optical_reflectance(lookup,a.thickness,iw24_077_f0(a));
    return 1.0-max(reflected.r,max(reflected.g,reflected.b));
}
/** @brief 自身方向背向入口保留 dot(L,-N)；旧调用者的几何表达式保持在原 wrapper。 */
float3 world_976c_back(PackedLitAttributes a,float3 n,float3 v,float3 l,float raw_nl,float back_nl){
    float roughness=iw24_primary_absorption_back_roughness(a.smoothness,
        iw24_077_f0(a).g,a.native_scatter_colour);
    float3 reflected=reflect(-v,n),h=normalize(l-reflected);
    float nh=dot(-n,h),nv=saturate(dot(n,v));
    float dv=iw24_primary_dv(max(roughness,asfloat(0x3c23d70au)),nh*nh,nv,back_nl);
    return iw24_primary_absorption_back_response(a.absorption,a.thickness,
        raw_nl,back_nl,world_976c_energy(a,back_nl),dv);
}
/** @brief 保留原方向行的 horizon×radiance→energy 与 (specular×horizon+back)×radiance 两路。 */
World976CComponents world_976c_components(PackedLitAttributes a,float3 n,float3 v,float3 l,float3 radiance){
    World976CComponents result=(World976CComponents)0;
    float raw_nl=dot(l,n),nl=saturate(raw_nl),back_nl=saturate(dot(l,-n));
    float3 specular=0.0;
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),nv=saturate(dot(n,v)),vh=dot(v,h);
        float dv=iw24_primary_dv(iw24_077_roughness(a),nh*nh,nv,abs(raw_nl));
        float square=saturate(a.thickness*a.thickness);
        float power=iw24_primary_thickness_power(1.0-abs(vh),square);
        precise float3 fresnel=power*(1.0-iw24_077_f0(a))+iw24_077_f0(a);
        float energy=world_976c_energy(a,raw_nl);
        iw24_PrimaryFrontComponents terms=iw24_primary_front_components(iw24_077_diffuse(a),
            fresnel,dv,raw_nl,vh,energy,a.native_occlusion,a.native_angular_gain,1.0);
        precise float3 diffuse_weight=terms.horizon*radiance;
        result.diffuse_weight=diffuse_weight*energy;
        specular=terms.specular*terms.horizon;
    }
    if(back_nl>0.0){
        specular=specular+world_976c_back(a,n,v,l,raw_nl,back_nl);
    }
    result.specular=specular*radiance;
    return result;
}
/** @brief 普通数值两路先各乘自身 coverage，Cd 仅在漫反射末端消费。 */
float3 world_976c_combine(PackedLitAttributes a,float3 diffuse_weight,float3 specular){
    precise float3 diffuse=diffuse_weight*a.opacity;
    diffuse=diffuse*iw24_077_diffuse(a);
    precise float3 reflected=specular*a.opacity;
    return diffuse+reflected;
}
/** @brief 自身 MRT1 原 RGB 两段 coverage 乘积的背景补系数；不填充原生帧。 */
float3 world_976c_destination(Surface s,PackedLitAttributes a){
    float nv=saturate(dot(normalize(a.normal),s.view_dir));
    // 固定单位数值权重只取共有 Beer 核；不表示原生灯、帧或 coverage 为单位值。
    float3 beer=iw24_primary_absorption_back_response(a.absorption,a.thickness,nv,1.0,1.0,1.0);
    precise float3 delta=beer*world_976c_energy(a,nv);
    delta=delta-1.0;
    precise float3 product=iw24_primary_sequential_coverage_product(delta,a.opacity);
    precise float3 loss=-0.0-product;
    return 1.0-loss;
}
float iw24_output_opacity(Surface s,PackedLitAttributes a){return a.opacity;}
float engine_opacity(PackedLitAttributes a){return a.opacity;}
float3 world_976c_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    World976CComponents terms=world_976c_components(a,n,v,l,float3(1,1,1));
    return world_976c_combine(a,terms.diffuse_weight,terms.specular)/PI;
}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.albedo;
    if(mode==2.0)return normalize(a.normal)*0.5+0.5;
    if(mode==3.0)return iw24_077_roughness(a).xxx;
    if(mode==4.0)return iw24_077_f0(a);
    if(mode==5.0)return a.native_occlusion.xxx;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 n=normalize(a.normal),v=s.view_dir,diffuse_weight=0.0,specular=a.emission;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        World976CComponents terms=world_976c_components(a,n,v,l,lights[i].radiance.xyz*attenuation);
        diffuse_weight+=terms.diffuse_weight/PI;
        specular+=terms.specular/PI;
    }
    float3 lit=world_976c_combine(a,diffuse_weight,specular);
    // 工作台环境与光度量约定独立于原生 SH / area-cap / native scene accumulation。
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))
            *frame.environment.y*a.opacity;
    }
    return scene?lit+world_976c_destination(s,a)*scene_sample(scene_uv(s.world_position)):lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
