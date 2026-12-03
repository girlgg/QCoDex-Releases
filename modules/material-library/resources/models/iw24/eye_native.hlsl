// Independently qualified FF24 PS224/VS756 local eye response.
// Native instance basis/pupil, colour replacement, light visibility and SH
// remain separate from the workbench geometry and illumination policy.
typedef iw24_EyeAttributes PackedEyeAttributes;
typedef PackedEyeAttributes MaterialAttributes;

float packed_eye_roughness(float3 normal) {
#ifdef QCODEX_MATERIAL_RAY_STAGE
    return 0.009999999776482582;
#else
    precise float3 widened=normalize(normal+abs(ddx_coarse(normal))+abs(ddy_coarse(normal)));
    precise float difference=dot(widened,normal)-1.0;
    precise float fourth_power=9.99999905104687e-9-difference*0.013571701943874359;
    return exp2(log2(fourth_power)*0.25);
#endif
}

float3 iw24_eye_directional_scatter(float3 light,float3 attenuated_iris,PackedEyeAttributes a) {
    // PS224 SSA1571..1631; the native .75 lookup/Lambert mixture is
    // distinct from FF25's raw-lookup scattering response.
    precise float2 xy=float2(dot(light,a.axis_a),dot(light,a.axis_b));
    precise float2 direction=xy/max(length(xy),1e-6);
    precise float2 plane=a.scatter_plane;
    precise float native_cosine=dot(light,-a.axis_c);
    precise float3 uvw=float3(
        0.5-plane.x*direction.x+plane.y*direction.y,
        2.0*abs(plane.x*direction.y+plane.y*direction.x),
        native_cosine*0.6788792610168457+0.30940189957618713);
    // Numerical signed volume remains active with material textures hidden.
    precise float sampled=ff24_eye_irradiance_texture.SampleLevel(ff24_eye_irradiance_sampler,uvw,0.0).r;
    precise float lambert=saturate(native_cosine);
    precise float irradiance=(sampled-lambert)*0.75+lambert;
    precise float perpendicular=dot(-a.axis_b,light);
    precise float t=saturate(abs(perpendicular));
    precise float ramp=saturate(1.0-(a.iris_uv.y-0.5)*2.5*sign(perpendicular));
    precise float power=exp2(log2(ramp)*8.0);
    precise float k=t*t*(1.0-a.sclera_weight)*(3.0-2.0*t)*(power-1.0)+1.0;
    precise float3 result=attenuated_iris*irradiance;
    return result*k;
}

float3 iw24_eye_native_diffuse(float3 light,float3 view,PackedEyeAttributes a) {
    // PS224 SSA1526..1570, 1632..1718, with the local file colours as
    // explicit inputs; native decals/scene colour replacement are not applied.
    precise float3 boundary=float3(0.4000000059604645,0.3499999940395355,0.30000001192092896);
    precise float3 cap=float3(1.2000000476837158,1.0499999523162842,0.9000000357627869);
    precise float3 low_scale=float3(0.9462815523147583,1.4228657484054565,2.2738847732543945);
    precise float3 high_scale=float3(0.9689923524856567,0.976085901260376,0.9823183417320251);
    precise float3 nd=max(((float3)(dot(light,normalize(a.geometric_normal)))),-boundary);
    precise float3 low=(cap-nd)*low_scale;
    low=low*exp2(log2(nd+boundary)*3.0);
    precise float3 sclera=select(nd<boundary,low,nd*high_scale);
    precise float3 tangent=cross(cross(a.geometric_normal,-a.axis_c),a.geometric_normal);
    precise float3 edge=a.edge_weight*float3(0.14000000059604645,0.10000000149011612,0.07000000029802322);
    sclera=sclera+edge*saturate(dot(light,tangent));

    precise float3 z=-a.axis_c;
    precise float3 blend=float3(0.6499999761581421,0.550000011920929,0.15000000596046448);
    precise float divisor=max(dot(light,z)*0.5+0.5,0.000009999999747378752);
    precise float3 wrap=0.0;
    for(uint channel=0u;channel<3u;++channel) {
        precise float3 normal=normalize(a.iris_normal+(z-a.iris_normal)*blend[channel]);
        precise float value=(dot(light,normal)*0.5+0.5)/divisor;
        wrap[channel]=min(max(value*2.0-1.0,0.0),2.0);
    }
    precise float3 view_energy=1.0-qcm_eye_fresnel(dot(view,a.geometric_normal),a.fresnel_fit);
    precise float3 iris=a.iris_colour*view_energy;
    iris=iw24_eye_directional_scatter(light,iris,a);
    iris=iris*wrap;
    precise float3 outer=sclera*a.sclera_colour;
    return (outer-iris)*a.sclera_weight+iris;
}

float3 iw24_eye_native_brdf(PackedEyeAttributes a,float3 view,float3 light) {
    precise float3 sum=view+light;
    precise float squared=dot(sum,sum);
    precise float3 specular=0.0;
    if(squared>0.0) {
        precise float3 half_vector=sum*rsqrt(squared);
        precise float nh=dot(a.specular_normal,half_vector);
        precise float nv=saturate(dot(a.specular_normal,view));
        precise float nl_absolute=abs(dot(a.specular_normal,light));
        precise float roughness=max(a.roughness,0.009999999776482582);
        precise float dv=iw24_primary_dv(roughness,nh*nh,nv,nl_absolute);
        // PS224 SSA1732..1808 has its own exponential Fresnel and no
        // additional Lambert factor in this primary specular accumulator.
        specular=qcm_eye_fresnel(dot(view,half_vector),a.fresnel_fit)*dv;
    }
    // Explicit workbench light-measure adaptation; native primary radiance,
    // shadow texture and later scene accumulators remain outside this boundary.
    return (iw24_eye_native_diffuse(light,view,a)+specular)/PI;
}

float engine_opacity(PackedEyeAttributes a) {return 1.0;}
float3 engine_debug(Surface s,PackedEyeAttributes a,float mode) {
    if(mode==1.0)return a.albedo;
    if(mode==2.0)return a.specular_normal*0.5+0.5;
    if(mode==3.0)return a.roughness.xxx;
    if(mode==4.0)return a.f0;
    if(mode==5.0)return 1.0;
    return 0.0;
}
float3 engine_shade(Surface s,PackedEyeAttributes a,bool scene) {
    float3 lit=0.0;
    for(uint i=0u;i<frame.light_count.x;++i) {
        float3 direction;float attenuation;
        scene_light_sample(lights[i],s.world_position,direction,attenuation);
        lit+=iw24_eye_native_brdf(a,s.view_dir,direction)*lights[i].radiance.xyz*attenuation;
    }
    if(frame.environment.y>0.0) {
        float3 reflection=reflect(-s.view_dir,a.specular_normal);
        lit+=(sh_irradiance(a.diffuse_normal)*a.albedo+
            scene_specular_environment(reflection,a.roughness)*a.f0)*frame.environment.y;
    }
    if(a.native_emission_enabled>0.5) {
        lit=lit+a.native_emission;
    }
    return lit;
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff) {return 0xffffffffu;}
