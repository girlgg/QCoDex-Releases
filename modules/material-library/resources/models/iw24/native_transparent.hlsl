// Independently qualified FF24 PS47df and PSa796 local transmission responses.
// Thickness, vertex coverage and later frame controls are distinct native chains.
typedef iw24_PackedLitAttributes PackedLitAttributes;
typedef PackedLitAttributes MaterialAttributes;
float iw24_transparent_square(PackedLitAttributes a){return saturate(a.thickness*a.thickness);}
float iw24_transparent_energy(PackedLitAttributes a,float light_normal){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(light_normal,a.smoothness)*0.984375+0.0078125,0.0);
    // PS47df SSA10120..10125: preserve the original RG/BA component arithmetic.
    float3 reflectance=iw24_primary_optical_reflectance(lookup,a.thickness,iw24_077_f0(a));
    return 1.0-max(reflectance.r,max(reflectance.g,reflectance.b));
}
float iw24_transparent_power(float value,float thickness_squared){
    return iw24_primary_thickness_power(value,thickness_squared);
}
float3 iw24_transparent_destination(Surface s,PackedLitAttributes a){
    // PS105c MRT1 is literal RGB1 under ONE/INV_SRC1_COLOR: destination is zero.
    if(a.native_full_destination_loss!=0.0)return 0.0;
    float nv=saturate(dot(normalize(a.normal),s.view_dir));
    precise float distance=a.thickness/max(nv,asfloat(0x3a83126fu));
    precise float3 power=a.absorption*asfloat(0xbfb8aa3bu);
    power=power*distance;
    float3 transmitted=select(a.absorption<127.0,saturate(exp2(power)),float3(0,0,0));
    precise float3 delta=transmitted*iw24_transparent_energy(a,nv);
    delta=delta-1.0;
    precise float3 loss=0.0;
    if(a.native_sequential_destination_coverage!=0.0){
        // a796/c964 keep the original two-stage products across their consumers.
        loss=iw24_primary_sequential_coverage_product(delta,a.opacity);
    }else{
        // 47df separately squares coverage before the RGB delta product.
        precise float coverage_squared=a.opacity*a.opacity;
        loss=coverage_squared*delta;
    }
    if(a.native_scalar_destination!=0.0){
        // PS0855 SSA11423..11430: original sequential products, plus one, then dot.
        precise float3 coefficient=loss+1.0;
        return dot(coefficient,float3(0.3333333432674408,0.3333333432674408,0.3333333432674408)).xxx;
    }
    loss=-0.0-loss;
    // Native MRT1 carries RGB loss, not a scalar alpha. The current workbench
    // composition uses its complementary background coefficient explicitly.
    return 1.0-loss;
}
float iw24_output_opacity(Surface s,PackedLitAttributes a){
    if(a.native_full_destination_loss!=0.0)return 1.0;
    return a.native_scalar_destination!=0.0?1.0-iw24_transparent_destination(s,a).x:a.opacity;
}
float3 iw24_transparent_brdf(PackedLitAttributes a,float3 n,float3 v,float3 l){
    float raw_nl=dot(n,l),nl=saturate(raw_nl),back_nl=saturate(-raw_nl);
    float3 f0=iw24_077_f0(a),cd=iw24_077_diffuse(a),response=0.0;
    if(nl>0.0){
        float3 h=normalize(v+l);
        float nh=dot(n,h),nv=saturate(dot(n,v)),vh=dot(v,h);
        float dv=iw24_primary_dv(iw24_077_roughness(a),nh*nh,nv,abs(raw_nl));
        float energy=iw24_transparent_energy(a,raw_nl);
        float power=iw24_transparent_power(1.0-abs(vh),iw24_transparent_square(a));
        response=iw24_primary_front_response_power(cd,f0,dv,raw_nl,vh,energy,
            a.native_occlusion,a.native_angular_gain,power);
    }
    // Only the independently qualified a796 wrapper publishes this actual path.
    if(a.native_back_response>0.5&&back_nl>0.0){
        response=response+iw24_primary_absorption_back(n,v,l,a.smoothness,f0.g,
            a.native_scatter_colour,a.absorption,a.thickness,iw24_transparent_energy(a,back_nl));
    }
    return response*a.opacity/PI;
}
float engine_opacity(PackedLitAttributes a){
    if(a.native_full_destination_loss!=0.0)return 1.0;
    return a.native_scalar_destination!=0.0?a.output_opacity:a.opacity;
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
    float3 n=normalize(a.normal),v=s.view_dir,lit=a.emission*a.opacity;
    for(uint i=0u;i<frame.light_count.x;++i){
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        lit+=iw24_transparent_brdf(a,n,v,l)*lights[i].radiance.xyz*attenuation;
    }
    // Workbench environment policy remains independent of native SH/frame inputs.
    if(frame.environment.y>0.0){
        float3 reflection=reflect(-v,n);
        lit+=(sh_irradiance(n)*iw24_077_diffuse(a)*a.native_occlusion+
            scene_specular_environment(reflection,iw24_077_roughness(a))*iw24_077_f0(a))
            *frame.environment.y*a.opacity;
    }
    // Keep original RGB/emission opacity weights; the fixed destination never reads scene colour.
    if(a.native_full_destination_loss!=0.0)return lit;
    return scene?lit+iw24_transparent_destination(s,a)*scene_sample(scene_uv(s.world_position)):lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
