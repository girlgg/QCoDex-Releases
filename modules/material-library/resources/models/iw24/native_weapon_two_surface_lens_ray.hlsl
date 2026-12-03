// Workbench full-sphere proposal/straight delta; no native refraction/frame default.
#define QCODEX_PATH_TRANSMISSION 1
float engine_path_coverage(MaterialAttributes a){return 1.0;}
float3 engine_path_transmission(Surface s,MaterialAttributes a){return saturate(1.0-a.output_opacity).xxx;}
float3 engine_path_transmission_direction(Surface s,MaterialAttributes a){return -s.view_dir;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.surface0.normal;
    response.diffuse=iw24_077_diffuse(a.surface0)+iw24_077_diffuse(a.surface1);
    response.f0=(iw24_077_f0(a.surface0)+iw24_077_f0(a.surface1))*0.5;
    response.roughness=iw24_077_roughness(a.surface0);
    response.occlusion=a.surface0.native_occlusion;
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){return a.frame_weight*iw24_weapon_two_brdf(a,view,incoming);}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
// Proposal only: both material normals must have nonzero sampling support.
float engine_path_back_probability(MaterialAttributes a){return 0.5;}
