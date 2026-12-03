// Own PSb26 material-local response. Native scene replacements, lamps,
// environment and implicit sampler state retain their separate partial scope.
typedef iw24_DualAnisotropicAbsorptionAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;

/** @brief 原 MRT1 为 RGB1，工作台按零目的贡献使用不透明覆盖；原 MRT0 alpha0 不作几何透明度。 */
float iw24_output_opacity(Surface s,PackedLitAttributes a){return 1.0;}

float iw24_weapon_anisotropic_energy(PackedLitAttributes a,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,a.shifted_smoothness)*0.984375+0.0078125,0.0);
    float3 reflectance=iw24_primary_optical_reflectance(lookup,a.surface.thickness,iw24_077_f0(a.surface));
    return 1.0-max(reflectance.r,max(reflectance.g,reflectance.b));
}

/** @brief 自身背向粗糙度直接进入各向异性 DV，不经光滑度反算或替换成单 DV。 */
float3 iw24_weapon_anisotropic_back(PackedLitAttributes a,float3 n,float3 v,float3 l,float opposite_energy){
    float raw_nl=dot(n,l),back_nl=saturate(-raw_nl),nv=saturate(dot(n,v));
    precise float distance=a.surface.thickness/max(abs(raw_nl),asfloat(0x3a83126fu));
    precise float3 power=a.surface.absorption*asfloat(0xbfb8aa3bu);
    power=power*distance;
    float3 beer=select(a.surface.absorption<127.0,saturate(exp2(power)),float3(0,0,0));
    precise float inverse_smoothness=1.0-a.shifted_smoothness;
    precise float coefficient=iw24_077_f0(a.surface).g*asfloat(0x40968520u);
    coefficient=coefficient+asfloat(0x3edb1bbdu);
    precise float roughness=inverse_smoothness*coefficient;
    roughness=roughness+dot(a.surface.native_scatter_colour,
        float3(asfloat(0x3e59b3d0u),asfloat(0x3f371759u),asfloat(0x3d93dd98u)));
    roughness=saturate(roughness);
    float3 reflected=reflect(-v,n),half_vector=normalize(l-reflected);
    float nh=dot(-n,half_vector);
    float dv=iw24_anisotropic_dv_at_roughness(max(roughness,asfloat(0x3c23d70au)),nh*nh,
        dot(a.shifted_direction,half_vector),nv,back_nl,a.anisotropy);
    precise float back_scale=min(1.0,asfloat(0x7fc00000u))*back_nl;
    precise float3 back=back_scale*beer;
    back=back*opposite_energy;
    return back*dv;
}

/** @brief 两套方向各算一次 DV，先保留 RGB lobe 合成，再进入唯一前向和独立背向项。 */
float3 iw24_weapon_anisotropic_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 f0=iw24_077_f0(a.surface),cd=iw24_077_diffuse(a.surface),response=0.0;
    if(nl>0.0){
        float3 half_vector=normalize(v+l);
        float nv=saturate(dot(n,v)),nh=dot(n,half_vector),raw_vh=dot(v,half_vector);
        float3 dv=iw24_dual_anisotropic_dv(a,nh*nh,half_vector,nv,abs(raw_nl));
        float thickness_squared=saturate(a.surface.thickness*a.surface.thickness);
        float power=iw24_primary_thickness_power(1.0-abs(raw_vh),thickness_squared);
        precise float3 fresnel=power*(1.0-f0)+f0;
        response=iw24_primary_front_response_rgb_dv(cd,fresnel,dv,raw_nl,raw_vh,
            iw24_weapon_anisotropic_energy(a,raw_nl),a.surface.native_occlusion,
            a.surface.native_angular_gain);
    }
    if(back_nl>0.0){
        response=response+iw24_weapon_anisotropic_back(a,n,v,l,
            iw24_weapon_anisotropic_energy(a,back_nl));
    }
    return response/PI;
}

float engine_opacity(PackedLitAttributes a){return 1.0;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.surface.albedo;
    if(mode==2.0)return normalize(a.surface.normal)*0.5+0.5;
    if(mode==3.0)return max(1.0-a.shifted_smoothness,asfloat(0x3c23d70au)).xxx;
    if(mode==4.0)return iw24_077_f0(a.surface);
    if(mode==5.0)return a.surface.native_occlusion.xxx;
    return 0.0;
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    float3 n=normalize(a.surface.normal),v=s.view_dir,lit=a.surface.emission*a.surface.opacity;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_weapon_anisotropic_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation*a.surface.opacity;
    }
    // Workbench environment uses the first material-local smoothness lane;
    // original SH/frame substitutions and native view sampling are separate.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        float roughness=max(1.0-a.shifted_smoothness,asfloat(0x3c23d70au));
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a.surface)*a.surface.native_occlusion+
            scene_specular_environment(reflection,roughness)*iw24_077_f0(a.surface))
            *frame.environment.y*a.surface.opacity;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
