typedef qcm_EyeAttributes SurfaceEyeAttributes;
// Explicit studio illumination for shared file-local eye fields.
// Native scatter, SG and native direct-specular equivalence are not claimed.
typedef SurfaceEyeAttributes MaterialAttributes;
float engine_opacity(SurfaceEyeAttributes a) { return 1.0; }
uint engine_coverage(float opacity,float dx,float dy,float cutoff) { return opacity>=cutoff?0xffffffffu:0u; }
float3 engine_debug(Surface s,SurfaceEyeAttributes a,float mode) {
    if(mode==1.0)return a.albedo;
    if(mode==2.0)return a.outer_normal*0.5+0.5;
    if(mode==3.0)return a.roughness;
    if(mode==4.0)return qcm_eye_f0(a.fresnel_fit);
    if(mode==5.0)return 1.0;
    return a.emissive;
}
float3 eye_local_specular(float3 n,float3 v,float3 l,SurfaceEyeAttributes a) {
    float nl=saturate(dot(n,l)),nv=max(saturate(dot(n,v)),0.0001);
    float3 sum=v+l; float magnitude=dot(sum,sum);
    if(nl<=0.0||magnitude<=0.00000001)return 0.0;
    float3 h=sum*rsqrt(magnitude);
    float nh=saturate(dot(n,h)),vh=saturate(dot(v,h));
    float alpha=max(a.roughness*a.roughness,0.0009),alpha2=alpha*alpha;
    float denominator=nh*nh*(alpha2-1.0)+1.0;
    float distribution=alpha2/(3.141592653589793*denominator*denominator);
    float gv=2.0*nv/(nv+sqrt(alpha2+(1.0-alpha2)*nv*nv));
    float gl=2.0*nl/(nl+sqrt(alpha2+(1.0-alpha2)*nl*nl));
    return qcm_eye_fresnel(vh,a.fresnel_fit)*(distribution*gv*gl/(4.0*nv));
}
float3 engine_shade(Surface s,SurfaceEyeAttributes a,bool scene) {
    float3 v=s.view_dir;
    float3 f=qcm_eye_fresnel(dot(v,a.outer_normal),a.fresnel_fit);
    float3 lit=0.0;
    for(uint i=0u;i<frame.light_count.x;++i) {
        LightGpu light=lights[i];float3 l=normalize(light.source.xyz);float attenuation=1.0;
        if(light.source.w>0.5) {
            float3 delta=light.source.xyz-s.world_position;
            float distance_squared=max(dot(delta,delta),0.0001);
            l=delta*rsqrt(distance_squared);
            attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/distance_squared;
        }
        float3 diffuse=a.albedo*(1.0-f)*(saturate(dot(a.diffuse_normal,l))/3.141592653589793);
        lit+=(diffuse+eye_local_specular(a.outer_normal,v,l,a))*light.radiance.xyz*attenuation;
    }
    if(frame.environment.y>0.0) {
        uint w,h,levels;environment_specular.GetDimensions(0u,w,h,levels);
        float3 reflection=reflect(-v,a.outer_normal);
        float3 reflected=environment_specular.SampleLevel(environment_sampler,latlong(reflection),a.roughness*max(float(levels)-1.0,0.0)).rgb;
        lit+=(sh_irradiance(a.diffuse_normal)*a.albedo*(1.0-f)+reflected*f)*frame.environment.y;
    }
    return (lit+a.emissive)*params.instance_radiance_scale;
}
