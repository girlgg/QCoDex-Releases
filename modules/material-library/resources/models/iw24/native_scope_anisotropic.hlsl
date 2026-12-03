/** @brief PS538 自身 source-local 双各向异性前向与视角 loss；完整帧与场景输入另由提供方拒绝缺席。 */
typedef iw24_DualAnisotropicAbsorptionAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float engine_opacity(PackedLitAttributes a){return 1.0;}
float3 engine_debug(Surface s,PackedLitAttributes a,float mode){
    if(mode==1.0)return a.surface.albedo;
    if(mode==2.0)return normalize(a.surface.normal)*0.5+0.5;
    if(mode==3.0)return max(1.0-a.shifted_smoothness,asfloat(0x3c23d70au)).xxx;
    return iw24_077_f0(a.surface);
}
float scope_anisotropic_energy(PackedLitAttributes a,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,a.shifted_smoothness)*0.984375+0.0078125,0.0);
    return iw24_primary_diffuse_energy(iw24_077_f0(a.surface),lookup.b,lookup.a);
}
float3 engine_shade(Surface s,PackedLitAttributes a,bool scene){
    if(!scene){discard;}
    float3 n=normalize(a.surface.normal),v=s.view_dir;
    float nv=saturate(dot(n,v));
    float3 diffuse_accum=0.0,specular_accum=0.0;
    for(uint light_index=0u;light_index<frame.light_count.x;++light_index){
        float3 direction;float attenuation;
        scene_light_sample(lights[light_index],s.world_position,direction,attenuation);
        float raw_nl=dot(n,direction);
        if(saturate(raw_nl)>0.0){
            float3 half_vector=normalize(v+direction);
            float nh=dot(n,half_vector),vh=dot(v,half_vector);
            float3 dv=iw24_dual_anisotropic_dv(a,nh*nh,half_vector,nv,abs(raw_nl));
            float3 f0=iw24_077_f0(a.surface);
            float power=iw24_primary_pow5(1.0-abs(vh));
            precise float3 fresnel=power*(1.0-f0)+f0;
            precise float3 specular=fresnel*dv;
            float energy=scope_anisotropic_energy(a,raw_nl);
            // Own C0.bit14/15 are off. Keep diffuse and specular components separate until their real consumers.
            iw24_PrimaryFrontComponents response=iw24_primary_front_components(float3(1,1,1),specular,1.0,
                raw_nl,vh,energy,a.surface.native_occlusion,a.surface.native_angular_gain,1.0);
            precise float3 radiance=lights[light_index].radiance.xyz*attenuation;
            // Existing workbench light-unit policy; native scene colour publication remains separate.
            radiance=radiance/PI;
            precise float3 visible=radiance*response.horizon;
            diffuse_accum=diffuse_accum+visible*response.diffuse;
            specular_accum=specular_accum+visible*response.specular;
        }
    }
    // Preserve coverage -> original Cd -> observed cb255.y for diffuse; specular has no extra Cd factor.
    precise float3 diffuse=diffuse_accum*a.surface.opacity;
    diffuse=diffuse*iw24_077_diffuse(a.surface);
    diffuse=diffuse*params.native_scope_frame_weight;
    precise float3 specular=specular_accum*a.surface.opacity;
    specular=specular*params.native_scope_frame_weight;
    precise float3 foreground=diffuse+specular;
    foreground=params.native_scope_photometric_gain*foreground;
    float3 loss=iw24_scope_anisotropic_loss(a.surface.opacity,scope_anisotropic_energy(a,nv),
        a.lobe_colour,params.native_scope_frame_weight);
    float maximum=max(max(foreground.r,foreground.g),foreground.b);
    maximum=max(maximum,max(max(loss.r,loss.g),loss.b));
    // Native unordered-greater keeps NaN; the ordered complement only discards finite <= threshold.
    if(maximum<=asfloat(0x38800000u)){discard;}
    foreground=min(foreground,32255.0);
    loss=min(loss,32255.0);
    return foreground+(1.0-loss)*scene_sample(scene_uv(s.world_position));
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return 0xffffffffu;}
