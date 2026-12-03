// Original static eye fields; native specialized lighting stays a workbench approximation.
typedef iw24_EyeAttributes PackedEyeAttributes;
typedef PackedEyeAttributes MaterialAttributes;
float packed_eye_roughness(float3 normal) {
#ifdef QCODEX_MATERIAL_RAY_STAGE
    // Ray hits have no raster footprint; retain the source unfiltered minimum.
    return 0.009999999776482582;
#else
    float3 widened=normalize(normal+abs(ddx_coarse(normal))+abs(ddy_coarse(normal)));
    float variance=max(9.99999905104687e-9-(dot(widened,normal)-1.0)*0.013571701943874359,9.99999905104687e-9);
    return max(sqrt(sqrt(variance)),0.009999999776482582);
#endif
}
float engine_opacity(PackedEyeAttributes a){return 1.0;}
float3 engine_debug(Surface s,PackedEyeAttributes a,float mode){
    if(mode==1.0)return a.albedo;if(mode==2.0)return a.specular_normal*0.5+0.5;
    if(mode==3.0)return a.roughness.xxx;if(mode==4.0)return a.f0;if(mode==5.0)return 1.0;return 0.0;
}
float3 packed_eye_brdf(PackedEyeAttributes a,float3 v,float3 l){
    float3 n=a.specular_normal;float ndl=max(dot(n,l),0.0),ndv=max(dot(n,v),0.0001);float3 h=normalize(v+l);
    float ndh=max(dot(n,h),0.0),vdh=max(dot(v,h),0.0),roughness=max(a.roughness,0.03);
    float alpha=roughness*roughness,a2=alpha*alpha,d=a2/(PI*pow(ndh*ndh*(a2-1.0)+1.0,2.0)),k=pow(roughness+1.0,2.0)/8.0;
    float g=(ndl/(ndl*(1.0-k)+k))*(ndv/(ndv*(1.0-k)+k));float3 f=a.f0+(1.0-a.f0)*pow(1.0-vdh,5.0);
    float3 diffuse=(1.0-f)*a.albedo*max(dot(a.diffuse_normal,l),0.0)/PI;return diffuse+d*g*f*ndl/max(4.0*ndl*ndv,0.0001);
}
float3 engine_shade(Surface s,PackedEyeAttributes a,bool scene){
    float3 lit=0.0;for(uint i=0u;i<frame.light_count.x;++i){float3 l=normalize(lights[i].source.xyz);float attenuation=1.0;
        if(lights[i].source.w>0.5){float3 delta=lights[i].source.xyz-s.world_position;float distance_squared=max(dot(delta,delta),0.0001);l=delta*rsqrt(distance_squared);attenuation=max(length(cross(lights[i].axis_u.xyz,lights[i].axis_v.xyz)),0.0001)/distance_squared;}
        lit+=packed_eye_brdf(a,s.view_dir,l)*lights[i].radiance.xyz*attenuation;
    }
    if(frame.environment.y>0.0){uint width,height,levels;environment_specular.GetDimensions(0u,width,height,levels);float3 reflection=reflect(-s.view_dir,a.specular_normal);
        float3 env_specular=environment_specular.SampleLevel(environment_sampler,latlong(reflection),max(a.roughness,0.03)*max(float(levels)-1.0,0.0)).rgb;
        lit+=(sh_irradiance(a.diffuse_normal)*a.albedo+env_specular*a.f0)*frame.environment.y;
    }return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return 0xffffffffu;}
