// Own PS0b799 and PSe7a preserve their two local material groups; source admission is independent.
typedef iw24_WeaponPairAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_output_opacity(Surface s,PackedLitAttributes a){return 1.0;}
/** @brief 本组自身 BA LUT 和可选薄膜修正；完整原 sampler 状态仍由来源范围另报。 */
float iw24_weapon_pair_energy(iw24_PackedLitAttributes surface,float film,float3 f0,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,surface.smoothness)*0.984375+0.0078125,0.0);
    precise float3 reflected=lookup.b*f0+lookup.a;
    if(film>0.0){
        float3 sample=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,float2(film,cosine),0.0).rgb;
        reflected=iw24_thin_film_lookup(reflected,f0,sample);
    }
    return 1.0-max(reflected.r,max(reflected.g,reflected.b));
}
float3 iw24_weapon_pair_fresnel(float3 f0,float film,float absolute_vh,float power){
    precise float3 result=power*(1.0-f0)+f0;
    if(film>0.0){
        float3 sample=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,float2(film,absolute_vh),0.0).rgb;
        result=iw24_thin_film_lookup(result,f0,sample);
    }
    return result;
}
/** @brief 同一真实工作台光源分别进入两组法线和原 DV，再按第一组 RGB 传输平方合成。
 * @note /PI 是工作台 BSDF measure 适配，不声称原生灯 writer 预除 PI；原灯宽、场景 SH 和过滤另报。
 */
float3 iw24_weapon_pair_brdf(PackedLitAttributes a,float3 view,float3 incoming){
    float3 half_vector=normalize(view+incoming);
    float raw_vh=dot(view,half_vector),absolute_vh=abs(raw_vh);
    float power=iw24_primary_pow5(1.0-absolute_vh);
    float angular_power=iw24_primary_pow5(1.0-raw_vh);
    float upper_nl=dot(a.upper.normal,incoming),lower_nl=dot(a.lower.normal,incoming);
    float upper_nv=saturate(dot(a.upper.normal,view)),lower_nv=saturate(dot(a.lower.normal,view));
    float upper_nh=dot(a.upper.normal,half_vector),lower_nh=dot(a.lower.normal,half_vector);
    float3 upper_f0=iw24_077_f0(a.upper),lower_f0=iw24_077_f0(a.lower);
    float upper_energy=iw24_weapon_pair_energy(a.upper,a.upper_film,upper_f0,upper_nl);
    float lower_energy=iw24_weapon_pair_energy(a.lower,a.lower_film,lower_f0,lower_nl);
    float upper_dv,lower_dv;
    if(a.anisotropic!=0u){
        upper_dv=iw24_weapon_pair_zero_axis_dv(iw24_077_roughness(a.upper),upper_nh*upper_nh,
            half_vector,upper_nv,abs(upper_nl));
        lower_dv=iw24_anisotropic_dv(a.lower.smoothness,lower_nh*lower_nh,dot(a.direction,half_vector),
            lower_nv,abs(lower_nl),a.anisotropy);
    }else{
        upper_dv=iw24_primary_dv(iw24_077_roughness(a.upper),upper_nh*upper_nh,upper_nv,abs(upper_nl));
        lower_dv=iw24_primary_dv(iw24_077_roughness(a.lower),lower_nh*lower_nh,lower_nv,abs(lower_nl));
    }
    float3 beer=iw24_weapon_pair_beer(a.upper.absorption,a.upper.thickness,abs(upper_nl));
    float3 transfer=iw24_weapon_pair_transfer(beer,upper_energy,a.upper_weight);
    return iw24_weapon_pair_response(iw24_077_diffuse(a.upper),iw24_077_diffuse(a.lower),
        iw24_weapon_pair_fresnel(upper_f0,a.upper_film,absolute_vh,power),
        iw24_weapon_pair_fresnel(lower_f0,a.lower_film,absolute_vh,power),upper_dv,lower_dv,
        iw24_primary_horizon(upper_nl,a.upper.native_occlusion),iw24_primary_horizon(lower_nl,a.lower.native_occlusion),
        upper_energy,lower_energy,a.upper.native_angular_gain,a.lower.native_angular_gain,angular_power,
        a.upper_weight,1.0,transfer)/PI;
}
float engine_opacity(PackedLitAttributes a){return 1.0;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.lower.albedo;
    if(mode==2.0)return normalize(a.lower.normal)*0.5+0.5;
    if(mode==3.0)return iw24_077_roughness(a.lower).xxx;
    if(mode==4.0)return iw24_077_f0(a.lower);
    if(mode==5.0)return a.lower.native_occlusion.xxx;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 lit=0.0;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 incoming;float attenuation;
        scene_light_sample(lights[i],s.world_position,incoming,attenuation);
        lit+=iw24_weapon_pair_brdf(a,s.view_dir,incoming)*lights[i].radiance.xyz*attenuation;
    }
    // Explicit workbench environment approximation; native two-group SH/SG/view tails are not reconstructed.
    if(frame.environment.y>0.0){
        float3 lower_environment=sh_irradiance(a.lower.normal)*iw24_077_diffuse(a.lower)*a.lower.native_occlusion;
        lower_environment+=scene_specular_environment(reflect(-s.view_dir,a.lower.normal),iw24_077_roughness(a.lower))*iw24_077_f0(a.lower);
        float3 upper_environment=sh_irradiance(a.upper.normal)*iw24_077_diffuse(a.upper)*a.upper.native_occlusion;
        upper_environment+=scene_specular_environment(reflect(-s.view_dir,a.upper.normal),iw24_077_roughness(a.upper))*iw24_077_f0(a.upper);
        lit+=(lower_environment+a.upper_weight*upper_environment)*frame.environment.y;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
